//! A Windows job object that ends its programs with the launcher: every handle to it is the
//! launcher's, so however the launcher goes (its window closed, a crash, Task Manager) Windows
//! closes the last one and ends what is in it (JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE). A process a
//! program starts is in its job too, also one whose parent has gone, which `taskkill /T` misses.

use std::io::Error;
use std::os::windows::io::{AsRawHandle, FromRawHandle, OwnedHandle};
use std::os::windows::process::CommandExt;
use std::process::{Child, Command};

use windows_sys::Win32::Foundation::INVALID_HANDLE_VALUE;
use windows_sys::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, Thread32First, Thread32Next, TH32CS_SNAPTHREAD, THREADENTRY32,
};
use windows_sys::Win32::System::JobObjects::{
    AssignProcessToJobObject, CreateJobObjectW, JobObjectExtendedLimitInformation, SetInformationJobObject,
    TerminateJobObject, JOBOBJECT_EXTENDED_LIMIT_INFORMATION, JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE,
};
use windows_sys::Win32::System::Threading::{
    OpenThread, ResumeThread, CREATE_NO_WINDOW, CREATE_SUSPENDED, THREAD_SUSPEND_RESUME,
};

pub struct JobObject(OwnedHandle);

impl JobObject {
    /// An empty job. Its handle is not inheritable: a program that held one would keep the job
    /// open after the launcher.
    fn new() -> Result<Self, Error> {
        // SAFETY: no attributes and no name; the handle returned is owned here.
        let raw = unsafe { CreateJobObjectW(std::ptr::null(), std::ptr::null()) };
        if raw.is_null() {
            return Err(Error::last_os_error());
        }
        // SAFETY: a valid handle nothing else owns.
        let job = JobObject(unsafe { OwnedHandle::from_raw_handle(raw) });
        let mut limits = JOBOBJECT_EXTENDED_LIMIT_INFORMATION::default();
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        // SAFETY: the pointer and the size are those of `limits`, which outlives the call.
        let set = unsafe {
            SetInformationJobObject(
                job.0.as_raw_handle(),
                JobObjectExtendedLimitInformation,
                (&raw const limits).cast(),
                size_of_val(&limits) as u32,
            )
        };
        if set == 0 {
            return Err(Error::last_os_error());
        }
        Ok(job)
    }

    /// Starts `cmd` in a job of its own. It starts suspended and runs once it is in the job, so
    /// that nothing it starts can be outside it.
    pub fn spawn(cmd: &mut Command) -> Result<(Child, Self), Error> {
        let job = Self::new()?;
        let mut child = cmd.creation_flags(CREATE_NO_WINDOW | CREATE_SUSPENDED).spawn()?;
        // SAFETY: both handles are valid while `job` and `child` live.
        let inside = unsafe { AssignProcessToJobObject(job.0.as_raw_handle(), child.as_raw_handle()) } != 0;
        let started = if inside { resume(child.id()) } else { Err(Error::last_os_error()) };
        if let Err(e) = started {
            let _ = child.kill();
            let _ = child.wait();
            return Err(e);
        }
        Ok((child, job))
    }

    /// Ends every program in the job.
    pub fn end(&self) -> Result<(), Error> {
        // SAFETY: a valid job handle.
        match unsafe { TerminateJobObject(self.0.as_raw_handle(), 1) } {
            0 => Err(Error::last_os_error()),
            _ => Ok(()),
        }
    }
}

/// Lets a process started suspended run: its one thread, found by its owner (std keeps the
/// thread's own handle to itself).
fn resume(pid: u32) -> Result<(), Error> {
    // SAFETY: a snapshot of the system's threads; the handle returned is owned here.
    let raw = unsafe { CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0) };
    if raw == INVALID_HANDLE_VALUE {
        return Err(Error::last_os_error());
    }
    // SAFETY: a valid handle nothing else owns.
    let snapshot = unsafe { OwnedHandle::from_raw_handle(raw) };
    let mut entry = THREADENTRY32 { dwSize: size_of::<THREADENTRY32>() as u32, ..Default::default() };
    // SAFETY: `entry` says its own size and outlives each call.
    let mut more = unsafe { Thread32First(snapshot.as_raw_handle(), &mut entry) } != 0;
    while more {
        if entry.th32OwnerProcessID == pid {
            // SAFETY: opens a thread by its id; the handle returned is owned here.
            let raw = unsafe { OpenThread(THREAD_SUSPEND_RESUME, 0, entry.th32ThreadID) };
            if raw.is_null() {
                return Err(Error::last_os_error());
            }
            // SAFETY: a valid handle nothing else owns.
            let thread = unsafe { OwnedHandle::from_raw_handle(raw) };
            // SAFETY: a valid thread handle with the right to resume it.
            return match unsafe { ResumeThread(thread.as_raw_handle()) } {
                u32::MAX => Err(Error::last_os_error()),
                _ => Ok(()),
            };
        }
        // SAFETY: as above.
        more = unsafe { Thread32Next(snapshot.as_raw_handle(), &mut entry) } != 0;
    }
    Err(Error::other("its thread was not found"))
}
