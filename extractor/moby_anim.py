"""Moby skeletons and animation sequences, as glTF-ready joints and keys.

Layouts and semantics follow ReRAC (ISC): docs/formats/moby_rac1.md §3-§4
and docs/plan/moby_animation.md, which read them from the game's
evaluator (fun_0020e0e0) and its per-tick step (fun_0020d580).

- Skeleton (class +0x14): one matrix per joint, four rows of four floats;
  rows 0-2 are the images of the axes, row 3 the translation in packed
  model units (x 1024). The game skins with F = P * S, P the joint's pose,
  so S is the inverse bind matrix; the rows' w lanes are never read.
- common_trans (class +0x18): 16 bytes per joint, the rest translation
  relative to the parent and a word that is 0 for a root, else
  0x70000000 + 0x40 * parent (a scratchpad address).
- Sequences: class +0x48 lists sequence offsets (0: empty). A sequence is
  a 0x1c-byte header (frame count at +0x10, a rate override at +0x18),
  then frame offsets. A frame is a 16-byte header (rate, time in 1/8
  ticks, payload qwords, quaternion bytes, scale count, translation
  offset and count), one quaternion per joint (4 x s16 / 32768), then
  scale records (3 x u16 / 4096, joint, flags: 0x80 inherited by the
  children, else applied after the chain) and translation records
  (3 x s16 in packed units, joint).
- A joint's local matrix is [R(q)^T * diag(s) | t]. R(q)^T is the
  rotation of the conjugate quaternion, so glTF gets (-x, -y, -z, w).
"""

from dataclasses import dataclass, field
import math
import struct

from formats import FormatError, span, unpack

TICKS_PER_SECOND = 60  # ReRAC infers a 60 Hz animation tick.
SCRATCHPAD = 0x70000000
# A channel whose keys all stay this close to the bind pose is left out
# (model units and scale factors; quaternion components use ROTATION).
# The game's rest translations and bind matrices disagree by about 1e-6.
TOLERANCE = 1e-5
ROTATION = 1e-4
ONE = (1.0, 1.0, 1.0)

Vec3 = tuple[float, float, float]
Quat = tuple[float, float, float, float]


@dataclass
class Joint:
    """A joint's bind pose relative to its parent, in model units."""
    parent: int | None
    translation: Vec3
    rotation: Quat
    scale: Vec3
    inverse_bind: list[float]  # Column-major 4x4: model space to joint space.
    post_scale: bool = False   # Some key scales it after the chain.


@dataclass
class Animation:
    """A sequence: key times in seconds and a value per key for each
    channel, keyed by (joint, path) with path "rotation", "translation",
    "scale" or "post_scale". Channels that stay at the bind pose are left
    out. A looping sequence repeats its first key at the end."""
    name: str
    times: list[float]
    tracks: dict[tuple[int, str], list[tuple]] = field(default_factory=dict)
    loop: bool = False


@dataclass
class Skeleton:
    joints: list[Joint]
    animations: list[Animation]


def inverse3(a):
    """Inverse of a 3x3 matrix (rows) and its determinant."""
    (p, q, r), (s, t, u), (v, w, x) = a
    det = p * (t * x - u * w) - q * (s * x - u * v) + r * (s * w - t * v)
    if not abs(det) > 1e-12:
        raise FormatError("singular moby skeleton matrix")
    return [[(t * x - u * w) / det, (r * w - q * x) / det, (q * u - r * t) / det],
            [(u * v - s * x) / det, (p * x - r * v) / det, (r * s - p * u) / det],
            [(s * w - t * v) / det, (q * v - p * w) / det, (p * t - q * s) / det]], det


def multiply(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def apply(a, v):
    return [sum(a[i][k] * v[k] for k in range(3)) for i in range(3)]


def normalised(q) -> Quat:
    length = math.sqrt(sum(c * c for c in q))
    if not length > 0.5:
        raise FormatError("invalid moby joint quaternion")
    return tuple(c / length for c in q)


def quaternion(m) -> Quat:
    """The unit quaternion (x, y, z, w), w >= 0, of a rotation matrix (rows, column vectors)."""
    trace = m[0][0] + m[1][1] + m[2][2]
    if trace > 0:
        s = 2 * math.sqrt(trace + 1)
        q = ((m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, s / 4)
    elif m[0][0] > m[1][1] and m[0][0] > m[2][2]:
        s = 2 * math.sqrt(1 + m[0][0] - m[1][1] - m[2][2])
        q = (s / 4, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s)
    elif m[1][1] > m[2][2]:
        s = 2 * math.sqrt(1 + m[1][1] - m[0][0] - m[2][2])
        q = ((m[0][1] + m[1][0]) / s, s / 4, (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s)
    else:
        s = 2 * math.sqrt(1 + m[2][2] - m[0][0] - m[1][1])
        q = ((m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, s / 4, (m[1][0] - m[0][1]) / s)
    return normalised(q if q[3] >= 0 else tuple(-c for c in q))


def nearest_rotation(m):
    """The rotation closest to m (rows, determinant > 0): the polar factor, by averaging m with
    its inverse transpose until it stops changing."""
    for _ in range(32):
        inverse, _ = inverse3(m)
        step = [[(m[r][c] + inverse[c][r]) / 2 for c in range(3)] for r in range(3)]
        change = max(abs(step[r][c] - m[r][c]) for r in range(3) for c in range(3))
        m = step
        if change < 1e-12:
            break
    return m


def decompose(a, t) -> tuple[Vec3, Quat, Vec3]:
    """Translation, rotation and scale of [a | t]. A sheared a (the arms of Barlow's turning
    platforms, class 2408) cannot be one; its rotation is the nearest one. The skin keeps the
    exact inverse bind matrix, which is what the port skins with."""
    scale = [math.sqrt(sum(a[r][c] ** 2 for r in range(3))) for c in range(3)]
    if min(scale) < 1e-9:
        # A joint collapsed to nothing in the bind pose (the Blaster's and the Pyrocitor's, parts
        # their animations scale up): no rotation of its own, its axes' lengths as they are.
        return tuple(t), (0.0, 0.0, 0.0, 1.0), tuple(s if s >= 1e-9 else 0.0 for s in scale)
    if inverse3(a)[1] < 0:
        scale[0] = -scale[0]  # Mirrored: flip one axis so that the rest is a rotation.
    rotation = [[a[r][c] / scale[c] for c in range(3)] for r in range(3)]
    if any(abs(sum(rotation[r][i] * rotation[r][j] for r in range(3)) - (i == j)) > 1e-4
           for i in range(3) for j in range(3)):
        rotation = nearest_rotation(rotation)
    return tuple(t), quaternion(rotation), tuple(scale)


def bind_pose(data: bytes, joint_count: int, skeleton: int, common: int,
              three_rows: bool = False) -> tuple[list[Joint], list[Vec3]]:
    """Joints in the bind pose the skeleton matrices invert, and each joint's
    rest translation from common_trans, in model units. THREE_ROWS: Deadlocked's matrices, three
    rows of four floats whose fourth column is the translation (Wrench's read_class)."""
    joints, matrices, rest = [], [], []
    for j in range(joint_count):
        if three_rows:
            stored = [unpack("<4f", data, skeleton + j * 48 + r * 16) for r in range(3)]
            rows = [row[:3] for row in stored] + [tuple(row[3] for row in stored)]
        else:
            rows = [unpack("<3f", data, skeleton + j * 64 + r * 16) for r in range(4)]
        if not all(math.isfinite(v) for row in rows for v in row):
            raise FormatError("invalid moby skeleton matrix")
        x, y, z, word = unpack("<3fI", data, common + j * 16)
        if three_rows:
            # Deadlocked names the parent by its number, with bit 7 sometimes set; 0x7f is none
            # (Wrench's recover_moby_joints).
            number = word & 0xff7f
            parent = None if number == 0x7f or j == 0 else number
            if parent is not None and parent >= j:
                raise FormatError("invalid moby joint parent")
        elif word == 0:
            parent = None
        elif word >= SCRATCHPAD and (word - SCRATCHPAD) % 0x40 == 0 and (word - SCRATCHPAD) // 0x40 < j:
            parent = (word - SCRATCHPAD) // 0x40
        else:
            raise FormatError("invalid moby joint parent")
        rest.append((x / 1024, y / 1024, z / 1024))
        # Column-vector form S = [a | b]: a's columns are the stored rows.
        a = [[rows[c][r] for c in range(3)] for r in range(3)]
        b = [v / 1024 for v in rows[3]]
        matrices.append((a, b))
        pose_a, _ = inverse3(a)  # The bind pose P = S^-1 ...
        pose_b = [-v for v in apply(pose_a, b)]
        if parent is not None:  # ... relative to the parent: S_parent * P.
            sa, sb = matrices[parent]
            pose_a, pose_b = multiply(sa, pose_a), [v + w for v, w in zip(apply(sa, pose_b), sb)]
        joints.append(Joint(parent, *decompose(pose_a, pose_b),
                            [v for row in rows[:3] for v in (*row, 0.0)] + [*b, 1.0]))
    return joints, rest


def _s16(v: int) -> int:
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def _s8(v: int) -> int:
    return v - 0x100 if v & 0x80 else v


def unpack_frame(base: bytes, src: int, ref: int, count: int) -> bytes:
    """Going Commando's packed frame, as its decoder (func_002A1130, the hero's pose layers'
    AdvanceAndDecodeAnimationFrames) unpacks it into a frame of the plain layout keys() reads.

    SRC: the sequence's key block (after its frame words, at the sequence's +0x13 byte times 4);
    REF: the frame's word, its low 28 bits the offset in BASE of the frame's own part. The key
    block holds `count` records of three s16 (each one's low two bits: keep it, add a signed byte
    times 4, add a packed 10-bit value times 4, or take the next halfword), then the extra records'
    counts (+4: scales, +5: translations) and records; the frame's part, a u16 rate divisor, the
    header's u16, then its byte, 10-bit and halfword streams (placed by the key block's first
    word) and the w signs. Written from the decompilation's functional C (nonmatching/functional/
    func_002A1130.c): the w of each quaternion is sqrt(1 - x^2 - y^2 - z^2), truncated."""
    part = ref & 0x0FFFFFFF
    frames, = unpack("<H", base, part)
    head, = unpack("<H", base, part + 2)
    c1, c2 = base[src + count * 6 + 4], base[src + count * 6 + 5]
    n = count + c1 + c2
    out = bytearray(16 + 16 * ((n + 1) >> 1))  # whole qwords, as the header counts them
    rate = 1.0 / frames if frames else 0.0
    out[0:16] = struct.pack("<fHHHHHH", rate, head, (n + 1) >> 1, count * 8, c1, (c1 + count) * 8, c2)
    word, = unpack("<I", base, src)
    packed = part + 4
    bytes_at = packed + ((word >> 10) & 0x7FF)
    halves = packed + (word & 0x3FF)
    shift = 22
    at = src + 4
    for j in range(count):
        comp = []
        for k in range(3):
            v, = unpack("<h", base, at + 2 * k)
            mode = v & 3
            if mode == 1:
                v += _s8(base[bytes_at]) << 2
                bytes_at += 1
            elif mode == 2:
                w32, = unpack("<I", base, packed)
                bits = ((w32 << shift) & 0xFFFFFFFF)
                bits = (bits - 0x100000000 if bits & 0x80000000 else bits) >> 22
                shift -= 10
                if shift <= 0:
                    shift = 22
                    packed += 4
                v += bits << 2
            elif mode == 3:
                v, = unpack("<h", base, halves)
                halves += 2
            comp.append(_s16(v))
        struct.pack_into("<3h", out, 16 + 8 * j, *comp)
        at += 6
    # The quaternions' w and their signs (8 a byte, the low bit first).
    flags = part + 4 + (word >> 21)
    bits, left = base[flags], 8
    flags += 1
    for j in range(count):
        x, y, z = (c / 32768.0 for c in struct.unpack_from("<3h", out, 16 + 8 * j))
        w2 = max(0.0, 1.0 - x * x - y * y - z * z)
        val = int(math.sqrt(w2) * 32768.0)
        if left <= 0:
            bits, left = base[flags], 7
            flags += 1
        else:
            left -= 1
        val = min(val, 0x7FFF)
        if bits & 1:
            val = -val
        bits >>= 1
        struct.pack_into("<h", out, 16 + 8 * j + 6, val)
    # The scale and translation records: each a key (three s16, its joint and flags as they are),
    # its shorts kept, moved by a signed byte times 4, or replaced by the next two bytes.
    rec = src + count * 6 + 6
    dst = 16 + 8 * count
    s = flags
    for left_n in (c1, c2):
        for _ in range(left_n):
            code = base[s]
            s += 1
            out[dst + 6:dst + 8] = base[rec + 6:rec + 8]
            for k in range(3):
                v, = unpack("<h", base, rec + 2 * k)
                mode = code & 3
                if mode == 1:
                    v += _s8(base[s]) << 2
                    s += 1
                elif mode == 2:
                    v = (_s8(base[s + 1]) << 8) | base[s]
                    s += 2
                struct.pack_into("<h", out, dst + 2 * k, _s16(v))
                code >>= 2
            rec += 8
            dst += 8
    return bytes(out)


def keys(base: bytes, at: int, joint_count: int, rest: list[Vec3]) -> tuple[list[float], list[dict], bool]:
    """A sequence's key times in ticks, each key's channel values, and whether it loops.

    Each interval lasts 1 / rate ticks: the sequence's rate override, or
    else the earlier frame's own rate. The last frame's rate leads back to
    the first; a rate of 0 there stops the sequence on its last frame. So
    does a negative one here (two classes on level 2), where the game would
    step backwards. A zero-length interval (rate infinity) drops its first
    key.
    """
    count, = unpack("<B", base, at + 0x10)
    override, = unpack("<f", base, at + 0x18)
    if not count or not (override == 0 or 0 < override < math.inf):
        raise FormatError("invalid moby sequence frame count or rate")
    times, values, tick = [], [], 0.0
    # Going Commando's hero keeps his frames packed (flags in a frame word's top four bits): the key
    # block past the frame words, at the sequence's +0x13 byte (0xFF: plain frames) times 4.
    extra = base[at + 0x13]
    keyblock = at + 0x1c + 4 * count + 4 * extra
    for k in range(count):
        frame, = unpack("<I", base, at + 0x1c + 4 * k)
        blob, start = base, frame
        if frame >> 28 and extra != 0xFF:
            try:
                blob, start = unpack_frame(base, keyblock, frame, joint_count), 0
            except (IndexError, struct.error, ZeroDivisionError) as exc:
                raise FormatError(f"packed moby frame: {exc}") from exc
            frame = 0
        rate, _, qwc, quat_bytes, scales, translations_at, translations = unpack("<fh5H", blob, start)
        if (frame >> 28 or quat_bytes != 8 * joint_count or translations_at != quat_bytes + 8 * scales
                or qwc != (translations_at + 8 * translations + 15) >> 4):
            raise FormatError("unexpected moby frame layout")
        payload = span(blob, start + 16, qwc * 16)
        key = {}
        for j in range(joint_count):
            x, y, z, w = unpack("<4h", payload, j * 8)
            key[(j, "rotation")] = normalised((-x / 32768, -y / 32768, -z / 32768, w / 32768))
            key[(j, "translation")] = rest[j]
            key[(j, "scale")] = key[(j, "post_scale")] = ONE
        for i in range(scales):
            sx, sy, sz, j, flags = unpack("<3H2B", payload, quat_bytes + i * 8)
            if j >= joint_count or flags & 0x7f:
                raise FormatError("invalid moby scale record")
            key[(j, "scale" if flags & 0x80 else "post_scale")] = (sx / 4096, sy / 4096, sz / 4096)
        for i in range(translations):
            tx, ty, tz, j, pad = unpack("<3h2B", payload, translations_at + i * 8)
            if j >= joint_count or pad:
                raise FormatError("invalid moby translation record")
            key[(j, "translation")] = (tx / 1024, ty / 1024, tz / 1024)
        if times and times[-1] == tick:
            times.pop()
            values.pop()
        times.append(tick)
        values.append(key)
        step = override or rate
        if k + 1 == count:
            loop = count > 1 and 0 < step < math.inf
            if loop:
                times.append(tick + 1 / step)
                values.append(values[0])
        elif not 0 < step <= math.inf:
            raise FormatError("invalid moby frame rate")
        elif step != math.inf:
            tick += 1 / step
    return times, values, loop


def skeleton(data: bytes, sequences: list[tuple[str, bytes, int]], three_rows: bool = False) -> Skeleton | None:
    """The class's joints in their bind pose and its animations, or None for
    a class without joints, skeleton matrices or sequences.

    sequences lists (name, data the frame offsets are relative to, offset). THREE_ROWS: the
    skeleton's matrices are 3x4 (Deadlocked; bind_pose).
    """
    joint_count = data[8]
    matrices, common = unpack("<2i", data, 0x14)
    if not joint_count or not matrices or not common:
        return None
    joints, rest = bind_pose(data, joint_count, matrices, common, three_rows)
    if not sequences:
        # No sequences of its own (Ratchet's come from ratchet_seq, or the game fills the slots at
        # run time): the skin still matters, the port poses it from the game's memory.
        return Skeleton(joints, [])
    decoded = [(name, *keys(base, at, joint_count, rest)) for name, base, at in sequences]

    def bind(channel):
        joint, path = joints[channel[0]], channel[1]
        return {"rotation": joint.rotation, "translation": joint.translation,
                "scale": joint.scale, "post_scale": ONE}[path]

    def moves(channel, value) -> bool:
        reference = bind(channel)
        if channel[1] == "rotation":  # q and -q are the same rotation.
            return min(sum((a - b) ** 2 for a, b in zip(value, reference)),
                       sum((a + b) ** 2 for a, b in zip(value, reference))) > ROTATION ** 2
        return max(abs(a - b) for a, b in zip(value, reference)) > TOLERANCE

    channels = sorted({channel for _, _, values, _ in decoded for key in values for channel, value in key.items()
                       if moves(channel, value)})
    if not channels:
        return Skeleton(joints, [])  # Every key is the bind pose; the skin is still needed.
    for joint, path in channels:
        joints[joint].post_scale |= path == "post_scale"
    animations = []
    for name, times, values, loop in decoded:
        animation = Animation(name, [t / TICKS_PER_SECOND for t in times], loop=loop)
        for channel in channels:
            track = [key[channel] for key in values]
            if not any(moves(channel, value) for value in track):
                continue  # Left at the bind pose, as OpenRAC Editor does for a missing track.
            if channel[1] == "rotation":  # Keep neighbours in one hemisphere.
                for i in range(1, len(track)):
                    if sum(a * b for a, b in zip(track[i], track[i - 1])) < 0:
                        track[i] = tuple(-c for c in track[i])
            animation.tracks[channel] = track
        if not animation.tracks:  # glTF needs a channel: hold joint 0 still.
            animation.tracks[(0, "rotation")] = [joints[0].rotation] * len(times)
        animations.append(animation)
    return Skeleton(joints, animations)


def class_sequences(data: bytes) -> list[tuple[str, bytes, int]]:
    """The class's own sequences: (name, blob, offset), named by slot."""
    count = data[0xc]
    offsets = unpack(f"<{count}i", data, 0x48)
    return [(f"seq_{i:02}", data, offset) for i, offset in enumerate(offsets) if offset > 0]


def ratchet_sequences(level) -> list[tuple[str, bytes, int]]:
    """Ratchet's sequences: the core index +0x78 points to 256 core offsets,
    each a sequence whose frame offsets are relative to itself. ReRAC takes
    the slot as the sequence number."""
    at, = unpack("<I", level.index, 0x78)
    if not at:
        return []
    return [(f"ratchet_seq_{i:03}", level.block(offset), 0)
            for i, offset in enumerate(unpack("<256i", level.index, at)) if offset > 0]
