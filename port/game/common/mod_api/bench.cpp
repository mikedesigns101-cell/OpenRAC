// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The mods' interface, OpenRAC Commando's 1.130 to 1.134, for a level editor's recipes
// (CommandoBench): a prop made solid (prop_solid, 1.130), a moby of a loaded class made anywhere
// (moby_create, 1.131), a level's own mobys and ties edited at each of its loads (moby_edit 1.132,
// tie_edit 1.133), and a moby's own seqs asked for and played (moby_anim_info, moby_play_anim,
// 1.134). The game's side is the host's (openrac_game_play solid_set and the rest; Going Commando:
// rac2/host/bench.c). Kept here: each solid's faces in its prop's coordinates, posed again from
// the prop's matrix when it changes (bench_frame, once a tick before the mods' frame callbacks); the
// edits, applied a few ticks into each load of their level; the ties moved, which the front end
// lays over the game's tie matrices (moved_ties).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <vector>

#include "mod_api/internal.h"
#include "mods.h"

namespace openrac::mods {

namespace {

struct SolidEntry {
    const openrac_mod* mod = nullptr;
    int prop = -1;
    std::vector<float> vertices;  // the prop's mesh coordinates, x y z each
    std::vector<std::uint16_t> triangles;
    int surface = OPENRAC_SOLID_SURFACE;
    int host = -1;
    bool placed = false;
    bool told = false;  // the log said once why it is not placed
    std::array<float, 16> matrix{};
};

struct Edit {
    const openrac_mod* mod = nullptr;
    int kind = 0;  // 0 a moby, 1 a tie
    openrac_level_edit e{};
};

struct MovedTie {
    std::uint32_t loads = 0;
    int tie = -1;
    std::array<float, 12> matrix{};
};

std::vector<SolidEntry> g_solids;
std::vector<Edit> g_edits;
std::mutex g_tie_lock;
std::vector<MovedTie> g_moved_ties;
std::uint32_t g_edit_loads = 0;
int g_edit_ticks = 0;

// The ticks into a load at which the edits are made: once the mobys' own starts have run, and
// again in case one of them put itself back.
constexpr int kEditFirstTick = 2;
constexpr int kEditAgainTick = 30;

bool finite_n(const float* v, int n) {
    return std::all_of(v, v + n, [](float f) { return std::isfinite(f); });
}

void solid_drop(SolidEntry& s) {
    if (s.host >= 0 && detail::g_play != nullptr && detail::g_play->solid_remove != nullptr) {
        detail::g_play->solid_remove(s.host);
    }
    s.host = -1;
}

// The tie matrix of a TRS: its columns the turned and scaled axes (Z·Y·X), then the place.
std::array<float, 12> tie_matrix(const openrac_level_edit& e) {
    const float cx = std::cos(e.rotation[0]), sx = std::sin(e.rotation[0]);
    const float cy = std::cos(e.rotation[1]), sy = std::sin(e.rotation[1]);
    const float cz = std::cos(e.rotation[2]), sz = std::sin(e.rotation[2]);
    // R = Rz * Ry * Rx, columns.
    const float r[3][3] = {
        {cz * cy, sz * cy, -sy},
        {cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx},
        {cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx},
    };
    const float s = e.scale > 0.0f ? e.scale : 1.0f;
    std::array<float, 12> m{};
    for (int c = 0; c < 3; ++c) {
        for (int k = 0; k < 3; ++k) {
            m[static_cast<std::size_t>(3 * c + k)] = r[c][k] * s;
        }
    }
    m[9] = e.position[0];
    m[10] = e.position[1];
    m[11] = e.position[2];
    return m;
}

void solids_frame() {
    if (g_solids.empty() || detail::g_play == nullptr || detail::g_play->solid_set == nullptr) {
        return;
    }
    const std::uint32_t loads = detail::loads_now();
    std::vector<float> world;
    std::lock_guard<std::mutex> lock(detail::g_props_lock);
    for (auto it = g_solids.begin(); it != g_solids.end();) {
        SolidEntry& s = *it;
        const detail::Prop& p = detail::g_props[static_cast<std::size_t>(s.prop)];
        if (p.mod != s.mod || p.loads != loads) {
            // The prop went (prop_remove, its level): its solid with it.
            solid_drop(s);
            it = g_solids.erase(it);
            continue;
        }
        ++it;
        if (!p.posed || p.attached_moby != 0) {
            continue;
        }
        const bool alive = s.host >= 0 && detail::g_play->solid_alive != nullptr
                           && detail::g_play->solid_alive(s.host) != 0;
        if (alive && s.placed && p.matrix == s.matrix) {
            continue;
        }
        const std::size_t n = s.vertices.size() / 3;
        world.resize(s.vertices.size());
        bool reach = true;
        for (std::size_t i = 0; i < n; ++i) {
            const float* v = &s.vertices[3 * i];
            for (int k = 0; k < 3; ++k) {
                const float w = p.matrix[static_cast<std::size_t>(k)] * v[0]
                                + p.matrix[static_cast<std::size_t>(4 + k)] * v[1]
                                + p.matrix[static_cast<std::size_t>(8 + k)] * v[2];
                world[3 * i + static_cast<std::size_t>(k)] = w;
                reach = reach && std::isfinite(w) && std::fabs(w) <= OPENRAC_SOLID_REACH;
            }
        }
        if (!reach) {
            if (!s.told) {
                std::fprintf(stderr, "[mods] prop %d's solid reaches past %.0f units of its place: not placed\n",
                             s.prop, static_cast<double>(OPENRAC_SOLID_REACH));
                s.told = true;
            }
            continue;
        }
        const float origin[3] = {p.matrix[12], p.matrix[13], p.matrix[14]};
        // Its own number even when its carrier went (a death's reload clears the mobys, not the program): asked for a
        // new one, each death kept the old ones taken, and the third had none left of the 64.
        const int id = detail::g_play->solid_set(
            s.host, origin, world.data(), static_cast<int>(n), s.triangles.data(),
            static_cast<int>(s.triangles.size() / 3), s.surface
        );
        if (id < 0) {
            if (!s.told) {
                std::fprintf(stderr, "[mods] prop %d's solid: the game had no room for it\n", s.prop);
                s.told = true;
            }
            s.host = -1;
            s.placed = false;
            continue;
        }
        s.host = id;
        s.placed = true;
        s.told = false;
        s.matrix = p.matrix;
    }
}

void edits_frame() {
    if (g_edits.empty() || detail::g_play == nullptr) {
        return;
    }
    std::int32_t level = -1;
    if (!detail::in_level(detail::phase_now(&level))) {
        return;
    }
    const std::uint32_t loads = detail::loads_now();
    if (loads != g_edit_loads) {
        g_edit_loads = loads;
        g_edit_ticks = 0;
        // The ties: hidden and moved for this load at once (picture only).
        std::vector<MovedTie> moved;
        for (const Edit& e : g_edits) {
            if (e.kind != 1 || e.e.level != level) {
                continue;
            }
            if ((e.e.flags & OPENRAC_EDIT_HIDE) != 0) {
                detail::api_tie_hide(const_cast<openrac_mod*>(e.mod), e.e.index, 1);
            } else if ((e.e.flags & (OPENRAC_EDIT_MOVE | OPENRAC_EDIT_TURN | OPENRAC_EDIT_SCALE)) != 0) {
                moved.push_back({loads, e.e.index, tie_matrix(e.e)});
            }
        }
        const std::lock_guard<std::mutex> lock(g_tie_lock);
        g_moved_ties = std::move(moved);
    }
    ++g_edit_ticks;
    const bool all = g_edit_ticks == kEditFirstTick || g_edit_ticks == kEditAgainTick;
    for (const Edit& e : g_edits) {
        if (e.kind != 0 || e.e.level != level) {
            continue;
        }
        const std::uint32_t f = e.e.flags;
        const bool hide = (f & OPENRAC_EDIT_HIDE) != 0;
        if (!all && !(hide && g_edit_ticks > kEditFirstTick)) {
            continue;
        }
        if (detail::g_play->moby_slot == nullptr) {
            return;
        }
        const std::int32_t slot = detail::g_play->moby_slot(e.e.index);
        if (slot < 0) {
            continue;
        }
        if ((f & OPENRAC_EDIT_REMOVE) != 0) {
            if (detail::g_play->moby_kill != nullptr && detail::g_play->moby_at != nullptr) {
                const gaddr m = detail::g_play->moby_at(slot);
                if (m != 0) {
                    detail::g_play->moby_kill(m);
                }
            }
            continue;
        }
        if (all && (f & OPENRAC_EDIT_MOVE) != 0 && detail::g_play->moby_relocate != nullptr) {
            float to[3] = {e.e.position[0], e.e.position[1], e.e.position[2]};
            detail::g_play->moby_relocate(slot, to, OPENRAC_RELOCATE_HOMES | OPENRAC_RELOCATE_ANYWHERE);
        }
        std::uint32_t t = 0;
        if (hide) {
            t |= 0x1u;
        }
        if (all && (f & OPENRAC_EDIT_TURN) != 0) {
            t |= 0x2u;
        }
        if (all && (f & OPENRAC_EDIT_SCALE) != 0) {
            t |= 0x4u;
        }
        if (t != 0 && detail::g_play->moby_transform != nullptr) {
            detail::g_play->moby_transform(slot, t, e.e.rotation, e.e.scale);
        }
    }
}

int add_edit(openrac_mod* mod, int kind, const openrac_level_edit* edit) {
    if (mod == nullptr || edit == nullptr || edit->size < sizeof(openrac_level_edit)
        || edit->level < 0 || edit->index < 0 || edit->index > 0xFFFF
        || !finite_n(edit->position, 3) || !finite_n(edit->rotation, 3) || !std::isfinite(edit->scale)
        || detail::g_play == nullptr
        || (kind == 0 && (detail::g_play->moby_slot == nullptr || detail::g_play->moby_transform == nullptr))) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    const std::uint32_t known = OPENRAC_EDIT_HIDE | OPENRAC_EDIT_REMOVE | OPENRAC_EDIT_MOVE
                                | OPENRAC_EDIT_TURN | OPENRAC_EDIT_SCALE;
    if ((edit->flags & ~known) != 0 || (kind == 1 && (edit->flags & OPENRAC_EDIT_REMOVE) != 0)
        || ((edit->flags & OPENRAC_EDIT_SCALE) != 0 && !(edit->scale > 0.0f))) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    std::erase_if(g_edits, [&](const Edit& e) {
        return e.mod == mod && e.kind == kind && e.e.level == edit->level && e.e.index == edit->index;
    });
    if (edit->flags == 0) {
        return OPENRAC_HOOK_OK;
    }
    if (g_edits.size() >= OPENRAC_LEVEL_EDITS_MAX) {
        return OPENRAC_HOOK_FULL;
    }
    Edit e;
    e.mod = mod;
    e.kind = kind;
    e.e = *edit;
    g_edits.push_back(e);
    // Asked while that level plays: made at once, as at its load.
    g_edit_loads = 0;
    return OPENRAC_HOOK_OK;
}

// The mods told when the game brings an enemy into play (on_moby_born, 1.136), in the order they
// asked; the game asks only while one is set (openrac_game_moby_born).
struct BornWatch {
    const openrac_mod* mod = nullptr;
    openrac_moby_born_fn fn = nullptr;
    void* user = nullptr;
};
std::vector<BornWatch> g_born;

void game_moby_born(std::int32_t slot, std::int32_t oclass, int reason, std::int32_t creator, int times) {
    // A moby the game made in a slot an override of a mod was set on (its class the same) is a new
    // moby: the override was the one before's.
    if (reason == OPENRAC_GAME_BORN_MADE) {
        const std::lock_guard<std::mutex> lock(detail::g_props_lock);
        detail::g_slot_models.erase(slot);
    }
    openrac_moby_born born{};
    born.size = sizeof born;
    born.slot = slot;
    born.oclass = oclass;
    born.reason = reason == OPENRAC_GAME_BORN_WAVE       ? OPENRAC_BORN_WAVE
                  : reason == OPENRAC_GAME_BORN_RELEASED ? OPENRAC_BORN_RELEASED
                                                         : OPENRAC_BORN_MADE;
    born.creator = creator;
    born.times = times;
    const std::vector<BornWatch> watches = g_born;
    for (const BornWatch& w : watches) {
        w.fn(w.user, &born);
    }
}

}  // namespace

void bench_frame() {
    solids_frame();
    edits_frame();
}

void bench_reset() {
    for (SolidEntry& s : g_solids) {
        solid_drop(s);
    }
    g_solids.clear();
    g_edits.clear();
    g_edit_loads = 0;
    g_born.clear();
    openrac_game_moby_born = nullptr;
    const std::lock_guard<std::mutex> lock(g_tie_lock);
    g_moved_ties.clear();
}

std::vector<std::pair<int, std::array<float, 12>>> moved_ties() {
    std::vector<std::pair<int, std::array<float, 12>>> out;
    const std::uint32_t loads = detail::loads_now();
    const std::lock_guard<std::mutex> lock(g_tie_lock);
    for (const MovedTie& t : g_moved_ties) {
        if (t.loads == loads) {
            out.emplace_back(t.tie, t.matrix);
        }
    }
    return out;
}

namespace detail {

int api_on_moby_born(openrac_mod* mod, openrac_moby_born_fn fn, void* user) {
    if (mod == nullptr || fn == nullptr || mod != g_loading_mod) {
        return OPENRAC_HOOK_TOO_LATE;
    }
    g_born.push_back({mod, fn, user});
    openrac_game_moby_born = game_moby_born;
    return OPENRAC_HOOK_OK;
}

int api_moby_health(int slot, float set, float* out) {
    if (g_play == nullptr || g_play->moby_health == nullptr || !std::isfinite(set)) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    float v[2] = {};
    if (g_play->moby_health(slot, set, v) != 0) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    if (out != nullptr) {
        out[0] = v[0];
        out[1] = v[1];
    }
    return OPENRAC_HOOK_OK;
}

int api_prop_solid(openrac_mod* mod, int id, const openrac_solid* solid) {
    if (mod == nullptr || g_play == nullptr || g_play->solid_set == nullptr || id < 0
        || id >= static_cast<int>(g_props.size())) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    {
        const std::lock_guard<std::mutex> lock(g_props_lock);
        if (own_prop(mod, id) == nullptr) {
            return OPENRAC_HOOK_UNKNOWN;
        }
    }
    auto found = std::find_if(g_solids.begin(), g_solids.end(), [&](const SolidEntry& s) {
        return s.mod == mod && s.prop == id;
    });
    if (solid == nullptr) {
        if (found != g_solids.end()) {
            solid_drop(*found);
            g_solids.erase(found);
        }
        return OPENRAC_HOOK_OK;
    }
    if (solid->size < sizeof(openrac_solid) || solid->surface < -1 || solid->surface > 0xFF) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    SolidEntry s;
    s.mod = mod;
    s.prop = id;
    s.surface = solid->surface < 0 ? OPENRAC_SOLID_SURFACE : solid->surface;
    if ((solid->flags & OPENRAC_SOLID_BOX) != 0) {
        const float* a = solid->box_min;
        const float* b = solid->box_max;
        if (!finite_n(a, 3) || !finite_n(b, 3) || !(b[0] > a[0] && b[1] > a[1] && b[2] > a[2])) {
            return OPENRAC_HOOK_UNKNOWN;
        }
        for (int i = 0; i < 8; ++i) {
            s.vertices.push_back((i & 1) ? b[0] : a[0]);
            s.vertices.push_back((i & 2) ? b[1] : a[1]);
            s.vertices.push_back((i & 4) ? b[2] : a[2]);
        }
        // Counter-clockwise seen from outside: -z, +z, -y, +y, -x, +x.
        s.triangles = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4,
                       2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    } else {
        if (solid->vertices == nullptr || solid->triangles == nullptr || solid->vertex_count < 3
            || solid->vertex_count > OPENRAC_SOLID_VERTICES_MAX || solid->triangle_count < 1
            || solid->triangle_count > OPENRAC_SOLID_TRIANGLES_MAX
            || !finite_n(solid->vertices, 3 * solid->vertex_count)) {
            return OPENRAC_HOOK_UNKNOWN;
        }
        s.vertices.assign(solid->vertices, solid->vertices + 3 * solid->vertex_count);
        s.triangles.assign(solid->triangles, solid->triangles + 3 * solid->triangle_count);
        for (const std::uint16_t t : s.triangles) {
            if (t >= solid->vertex_count) {
                return OPENRAC_HOOK_UNKNOWN;
            }
        }
    }
    if ((solid->flags & OPENRAC_SOLID_TWO_SIDED) != 0) {
        const std::size_t n = s.triangles.size();
        for (std::size_t i = 0; i < n; i += 3) {
            s.triangles.push_back(s.triangles[i]);
            s.triangles.push_back(s.triangles[i + 2]);
            s.triangles.push_back(s.triangles[i + 1]);
        }
    }
    if (s.triangles.size() / 3 > OPENRAC_SOLID_TRIANGLES_MAX) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    if (found != g_solids.end()) {
        s.host = found->host;  // the same game solid, its faces changed at the next tick
        *found = std::move(s);
        return OPENRAC_HOOK_OK;
    }
    if (g_solids.size() >= OPENRAC_SOLIDS_MAX) {
        return OPENRAC_HOOK_FULL;
    }
    g_solids.push_back(std::move(s));
    return OPENRAC_HOOK_OK;
}

int api_moby_create(openrac_mod* mod, const openrac_moby_create* create) {
    std::int32_t level = -1;
    if (mod == nullptr || create == nullptr || create->size < sizeof(openrac_moby_create)
        || g_play == nullptr || g_play->moby_create == nullptr || create->oclass < 0
        || !finite_n(create->position, 3) || !finite_n(create->rotation, 3)
        || !std::isfinite(create->scale) || create->scale < 0.0f
        || (create->flags & ~0x7Fu) != 0 || !in_level(phase_now(&level))) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    const bool turned = create->rotation[0] != 0.0f || create->rotation[1] != 0.0f
                        || create->rotation[2] != 0.0f;
    const std::int32_t got = g_play->moby_create(
        create->oclass, create->like, create->position, turned ? create->rotation : nullptr,
        create->scale, create->flags
    );
    return got >= 0 || got <= OPENRAC_RELOCATE_NO_FLOOR ? got : OPENRAC_HOOK_UNKNOWN;
}

int api_moby_edit(openrac_mod* mod, const openrac_level_edit* edit) {
    return add_edit(mod, 0, edit);
}

int api_tie_edit(openrac_mod* mod, const openrac_level_edit* edit) {
    return add_edit(mod, 1, edit);
}

int api_moby_anim_info(int slot, int seq, openrac_moby_anim* out) {
    if (out == nullptr || out->size < sizeof(openrac_moby_anim) || g_play == nullptr
        || g_play->moby_anim_info == nullptr) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    std::int32_t v[5] = {};
    float speed = 0.0f;
    if (g_play->moby_anim_info(slot, seq, v, &speed) != 0) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    out->seqs = v[0];
    out->frames = v[1];
    out->playable = v[2];
    out->seq = v[3];
    out->frame = v[4];
    out->speed = speed;
    return OPENRAC_HOOK_OK;
}

int api_moby_play_anim(
    openrac_mod* mod, int slot, int seq, int frame, float blend_ticks, float speed, std::uint32_t flags
) {
    if (mod == nullptr || g_play == nullptr || g_play->moby_play_anim == nullptr
        || (flags & ~(OPENRAC_MOBY_ANIM_KEEP | OPENRAC_MOBY_ANIM_RELEASE)) != 0
        || !std::isfinite(blend_ticks) || !std::isfinite(speed)) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    const int got = g_play->moby_play_anim(slot, seq, frame, blend_ticks, speed, flags);
    return got == 0 ? OPENRAC_HOOK_OK : got == -2 ? OPENRAC_HOOK_REFUSED : OPENRAC_HOOK_UNKNOWN;
}

}  // namespace detail

}  // namespace openrac::mods
