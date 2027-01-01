XBE_TITLE = RedFaction-Reconstruction
NXDK_DIR ?= /c/nxdk
NXDK_SDL = y
PROJECT_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
OUTPUT_DIR = $(PROJECT_ROOT)/build/xbox/disc
GEN_XISO = redfaction-diagnostic.iso
SRCS = $(PROJECT_ROOT)/src/core/audio.c $(PROJECT_ROOT)/src/core/music.c $(PROJECT_ROOT)/src/core/vpp.c $(PROJECT_ROOT)/src/core/checksum.c $(PROJECT_ROOT)/src/core/level.c $(PROJECT_ROOT)/src/core/editor_brush.c $(PROJECT_ROOT)/src/core/geometry.c $(PROJECT_ROOT)/src/core/preview.c $(PROJECT_ROOT)/src/core/image.c $(PROJECT_ROOT)/src/core/hud_assets.c $(PROJECT_ROOT)/src/core/menu_assets.c $(PROJECT_ROOT)/src/core/ps2_menu.c $(PROJECT_ROOT)/src/core/pss.c $(PROJECT_ROOT)/src/core/mpeg2_intra.c $(PROJECT_ROOT)/src/core/hud_scope.c $(PROJECT_ROOT)/src/core/material.c $(PROJECT_ROOT)/src/platform/xbox/menu_audio.c $(PROJECT_ROOT)/src/platform/xbox/igr.c $(PROJECT_ROOT)/src/platform/xbox/ps2_frontend.c $(PROJECT_ROOT)/src/platform/xbox/main.c $(PROJECT_ROOT)/src/platform/xbox/renderer.c
SHADER_OBJS = $(PROJECT_ROOT)/src/platform/xbox/particle_vertex.inl $(PROJECT_ROOT)/src/platform/xbox/particle_fragment.inl $(PROJECT_ROOT)/src/platform/xbox/preview_vertex.inl $(PROJECT_ROOT)/src/platform/xbox/preview_fragment.inl
SHADER_OBJS += $(PROJECT_ROOT)/src/platform/xbox/movie_fragment.inl $(PROJECT_ROOT)/src/platform/xbox/solid_fragment.inl $(PROJECT_ROOT)/src/platform/xbox/world_vertex.inl $(PROJECT_ROOT)/src/platform/xbox/skinned_vertex.inl $(PROJECT_ROOT)/src/platform/xbox/rigid_vertex.inl
SRCS += $(PROJECT_ROOT)/src/core/geomod.c
SRCS += $(PROJECT_ROOT)/src/platform/xbox/fast_mem.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_notify.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_solid_clip.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_campaign_wall.c
SRCS += $(PROJECT_ROOT)/src/core/liquid_wave.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_campaign_room.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_piece_bank.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_subdivide.c
SRCS += $(PROJECT_ROOT)/src/core/debris_audio.c
SRCS += $(PROJECT_ROOT)/src/core/glass.c
SRCS += $(PROJECT_ROOT)/src/core/decal.c
SRCS += $(PROJECT_ROOT)/src/core/shadow.c
SRCS += $(PROJECT_ROOT)/src/core/defuse.c
SRCS += $(PROJECT_ROOT)/src/core/pieces.c
SRCS += $(PROJECT_ROOT)/src/core/collision_composition.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_publication.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_authored_post.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_publication_binding.c
SRCS += $(PROJECT_ROOT)/src/core/checkpoint_file.c
SRCS += $(PROJECT_ROOT)/src/core/player_checkpoint.c
SRCS += $(PROJECT_ROOT)/src/core/vehicle_checkpoint.c $(PROJECT_ROOT)/src/core/apc_checkpoint.c $(PROJECT_ROOT)/src/core/jeep_checkpoint.c $(PROJECT_ROOT)/src/core/fighter_checkpoint.c $(PROJECT_ROOT)/src/core/clutter_checkpoint.c $(PROJECT_ROOT)/src/core/weapon_modes_checkpoint.c
SRCS += $(PROJECT_ROOT)/src/core/checkpoint_placement.c
SRCS += $(PROJECT_ROOT)/src/core/authored_reset_placement.c
SRCS += $(PROJECT_ROOT)/src/core/composed_checkpoint.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_authored_identity.c
SRCS += $(PROJECT_ROOT)/src/core/authored_identity_capture.c
SRCS += $(PROJECT_ROOT)/src/core/authored_checkpoint_layout.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_publication_digest.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_collision_digest.c
SRCS += $(PROJECT_ROOT)/src/core/geomod_retained_material_digest.c
SRCS += $(PROJECT_ROOT)/src/core/authored_owner_extension.c $(PROJECT_ROOT)/src/core/clutter_gameplay.c $(PROJECT_ROOT)/src/core/clutter_damage.c
SRCS += $(PROJECT_ROOT)/src/platform/xbox/checkpoint_storage.c
SRCS += $(PROJECT_ROOT)/src/platform/xbox/checkpoint_fixture.c
SRCS += $(PROJECT_ROOT)/src/platform/xbox/input.c
SRCS += $(PROJECT_ROOT)/src/platform/xbox/file_io.c
SRCS += $(PROJECT_ROOT)/src/platform/xbox/settings_storage.c
SRCS += $(PROJECT_ROOT)/src/platform/xbox/audio.c
APU_BACKEND = $(PROJECT_ROOT)/build/nxaudio
ifeq ($(wildcard $(APU_BACKEND)/audio_core.c),)
$(error Run python tools/build_apu_probe.py --backend-only before the Xbox build)
endif
APU_SRCS = $(APU_BACKEND)/audio_core.c $(APU_BACKEND)/audio_buffer.c $(APU_BACKEND)/audio_voice.c
SRCS += $(APU_SRCS)
SRCS += $(PROJECT_ROOT)/src/core/event_cycle.c
SRCS += $(PROJECT_ROOT)/src/core/event_threshold.c
SRCS += $(PROJECT_ROOT)/src/core/event.c
SRCS += $(PROJECT_ROOT)/src/core/cutscene.c
SRCS += $(PROJECT_ROOT)/src/core/campaign.c
SRCS += $(PROJECT_ROOT)/src/core/frame_clock.c
SRCS += $(PROJECT_ROOT)/src/core/settings_ini.c
SRCS += $(PROJECT_ROOT)/src/core/object_registry.c
SRCS += $(PROJECT_ROOT)/src/core/lightmap.c
SRCS += $(PROJECT_ROOT)/src/core/eye.c
SRCS += $(PROJECT_ROOT)/src/core/bolt.c
SRCS += $(PROJECT_ROOT)/src/core/model.c
SRCS += $(PROJECT_ROOT)/src/core/model_bounds.c
SRCS += $(PROJECT_ROOT)/src/core/motion.c
SRCS += $(PROJECT_ROOT)/src/core/timer.c
SRCS += $(PROJECT_ROOT)/src/core/random.c
SRCS += $(PROJECT_ROOT)/src/core/movement.c
SRCS += $(PROJECT_ROOT)/src/core/swim.c
SRCS += $(PROJECT_ROOT)/src/core/liquid_damage.c
SRCS += $(PROJECT_ROOT)/src/core/collision.c
SRCS += $(PROJECT_ROOT)/src/core/turn.c
SRCS += $(PROJECT_ROOT)/src/core/burn.c
SRCS += $(PROJECT_ROOT)/src/core/entity.c
SRCS += $(PROJECT_ROOT)/src/core/player.c
SRCS += $(PROJECT_ROOT)/src/core/physics.c
SRCS += $(PROJECT_ROOT)/src/core/vehicle_rigid.c $(PROJECT_ROOT)/src/core/vehicle_submersible.c $(PROJECT_ROOT)/src/core/submarine_checkpoint.c $(PROJECT_ROOT)/src/core/vehicle_suspension.c
SRCS += $(PROJECT_ROOT)/src/core/grenade_flight.c $(PROJECT_ROOT)/src/core/grenade_throw.c
SRCS += $(PROJECT_ROOT)/src/core/hitscan_select.c $(PROJECT_ROOT)/src/core/weapon_precision.c
SRCS += $(PROJECT_ROOT)/src/core/weapon_scope.c
SRCS += $(PROJECT_ROOT)/src/core/weapon_scanner.c
SRCS += $(PROJECT_ROOT)/src/core/weapon.c
SRCS += $(PROJECT_ROOT)/src/core/effect.c
SRCS += $(PROJECT_ROOT)/src/core/particle_pool.c
SRCS += $(PROJECT_ROOT)/src/core/level_particles.c
SRCS += $(PROJECT_ROOT)/src/core/visibility.c
SRCS += $(PROJECT_ROOT)/src/core/debris_visibility.c
SRCS += $(PROJECT_ROOT)/src/core/motion_file.c
SRCS += $(PROJECT_ROOT)/src/core/model_file.c
SRCS += $(PROJECT_ROOT)/src/core/entity_assets.c
SRCS += $(PROJECT_ROOT)/src/diagnostic/animation.c
SRCS += $(PROJECT_ROOT)/src/diagnostic/scene.c
# Preserve the existing shared optimization policy for project and SDK code.
CFLAGS += -O2
# Language, project macros/includes and stack reports belong to project objects.
RF_PROJECT_CFLAGS := -DRF_IMAGE_XBOX_NATIVE -std=c11 -fstack-usage -I$(PROJECT_ROOT)/include
# Capture aid: open one PS2 menu screen directly (see player_frontend in main.c).
ifdef RF_PS2_MENU_PREVIEW
RF_PROJECT_CFLAGS += -DRF_PS2_MENU_PREVIEW=$(RF_PS2_MENU_PREVIEW)
endif
RF_GEOMOD_EXPANDED_PROFILE ?= 0
ifeq ($(RF_GEOMOD_EXPANDED_PROFILE),1)
RF_PROJECT_CFLAGS += -DRF_GEOMOD_CUT_LIMIT=16 -DRF_GEOMOD_WORK_VERTICES=9216 -DRF_GEOMOD_WORK_FACES=2048 -DRF_GEOMOD_PUBLICATION_VERTICES=9216 -DRF_GEOMOD_PUBLICATION_FACES=2048 -DRF_CHECKPOINT_FILE_MAX=294912 -DRF_GEOMOD_LIGHTMAP_LIMIT=2048 -DSCENE_TERRAIN_SOURCE_VERTICES=9216 -DSCENE_TERRAIN_FACES=2048 -DSCENE_TERRAIN_DRAW_BUDGET=1048576 -DSCENE_TERRAIN_CORE_BUDGET=2359296 -DSCENE_TERRAIN_ATLAS_BUDGET=1572864 -DSCENE_AUTHORED_DIGEST_BUDGET=1048576 -DSCENE_AUTHORED_WRITER_BUDGET=2097152 -DSCENE_DESTRUCTION_BUDGET=16777216
endif
# Connected destruction plus fragment extraction exceeds NXDK's default 64 KiB
# main-thread stack (native reset/save/reload/rocket replay). Reserve 128 KiB;
# cxbe copies the PE stack reserve into the XBE stack commit on stock 64 MiB.
LDFLAGS += -map:main.map -entry:rf_diagnostic_start -stack:131072
SRCS += $(PROJECT_ROOT)/src/core/player_weapon.c
SRCS += $(PROJECT_ROOT)/src/core/remote_charge.c $(PROJECT_ROOT)/src/core/remote_checkpoint.c
SRCS += $(PROJECT_ROOT)/src/core/event_hit.c
SRCS += $(PROJECT_ROOT)/src/core/campaign_goals_checkpoint.c $(PROJECT_ROOT)/src/core/npc_checkpoint.c
SRCS += $(PROJECT_ROOT)/src/core/world_checkpoint.c
SRCS += $(PROJECT_ROOT)/src/core/mover_checkpoint.c $(PROJECT_ROOT)/src/core/campaign_pickups_checkpoint.c $(PROJECT_ROOT)/src/core/campaign_triggers_checkpoint.c $(PROJECT_ROOT)/src/core/event_checkpoint.c
SRCS += $(PROJECT_ROOT)/src/core/flame_stream.c
# Opt-in memory audit (make RF_HEAP_AUDIT=1): every project allocation records
# its source file and line; live bytes per site reach the RAM log.
SRCS += $(PROJECT_ROOT)/src/core/heap_audit.c
RF_HEAP_AUDIT ?= 0
ifeq ($(RF_HEAP_AUDIT),1)
RF_PROJECT_CFLAGS += -DRF_HEAP_AUDIT -include $(PROJECT_ROOT)/include/rf/heap_audit.h
endif
# Repository-owned, source-pinned PDCLib close-status correction.
RF_CHECKED_STDIO := $(PROJECT_ROOT)/build/checked-stdio/fclose.c
SRCS += $(RF_CHECKED_STDIO)
# Snapshot only this project's sources, including its adapted APU backend,
# before NXDK adds its separate library dependency graph.
RF_PROJECT_OBJS := $(addsuffix .obj, $(basename $(SRCS)))
# Repository-owned, source-pinned pbkit copy with a selectable frame-buffer
# count (720p double buffering). Compiled with the SDK's own flags; its
# symbols replace libpbkit's pbkit.obj, which is then never pulled in.
RF_CHECKED_PBKIT := $(PROJECT_ROOT)/build/checked-pbkit/pbkit.c
SRCS += $(RF_CHECKED_PBKIT)
include $(NXDK_DIR)/Makefile
# Project compile policy stays off SDK sources and shader/tool prerequisites.
# NXDK keeps its upstream dialect; the APU C23 overrides remain last below.
$(RF_PROJECT_OBJS): private CFLAGS += $(RF_PROJECT_CFLAGS) -Wall -Wextra -Werror
$(APU_SRCS:.c=.obj): private CFLAGS += -std=c23 -Wno-unused-function -I$(APU_BACKEND)/include
$(PROJECT_ROOT)/src/platform/xbox/audio.obj: private CFLAGS += -std=c23 -I$(APU_BACKEND)/include
# The C library's own close path frees library-owned buffers: keep it unaudited.
$(RF_CHECKED_STDIO:.c=.obj): private CFLAGS += -DRF_HEAP_AUDIT_IMPLEMENTATION

# Windows clang emits D:/ dependency targets while this make uses /d/ paths.
# Explicit project-header prerequisites keep shared ABI edits from leaving stale
# objects until dependency paths are normalized throughout the toolchain.
$(filter %.obj,$(SRCS:.c=.obj)): $(wildcard $(PROJECT_ROOT)/include/rf/*.h) $(PROJECT_ROOT)/src/platform/xbox/renderer.h
$(filter %.obj,$(SRCS:.c=.obj)): $(PROJECT_ROOT)/platforms/xbox/Makefile
$(PROJECT_ROOT)/src/platform/xbox/renderer.obj: $(SHADER_OBJS) $(PROJECT_ROOT)/src/platform/xbox/retained_models.h $(PROJECT_ROOT)/src/platform/xbox/world_fog.h

$(PROJECT_ROOT)/src/platform/xbox/main.obj: $(wildcard $(PROJECT_ROOT)/tests/*_fixture.h)
$(PROJECT_ROOT)/src/platform/xbox/main.obj: $(PROJECT_ROOT)/src/platform/xbox/ram_log.inc
$(PROJECT_ROOT)/src/platform/xbox/main.obj $(PROJECT_ROOT)/src/platform/xbox/settings_storage.obj: $(PROJECT_ROOT)/src/platform/xbox/settings_storage.h $(PROJECT_ROOT)/src/platform/xbox/input.h

# Scene implementation includes share the Windows dependency-path mismatch above.
# Recompile their owner when any include changes; otherwise a new executable can
# silently link stale gameplay code despite a successful incremental build.
$(PROJECT_ROOT)/src/diagnostic/scene.obj: $(wildcard $(PROJECT_ROOT)/src/diagnostic/*.inc)

# Shared class-physics layout must invalidate every potential ABI consumer.
$(filter %.obj,$(SRCS:.c=.obj)): $(PROJECT_ROOT)/include/rf/entity_assets.h

# Profile switches invalidate all project objects, including shared ABI users.
$(filter %.obj,$(SRCS:.c=.obj)): $(PROJECT_ROOT)/build/xbox/geomod-profile.stamp



# Always validate the SDK source, even with an existing generated object.
# The generator preserves output mtime when its authenticated bytes match.
.PHONY: rf_checked_stdio_validate
rf_checked_stdio_validate:
	python3 $(PROJECT_ROOT)/tools/prepare_checked_stdio.py --nxdk-dir "$(NXDK_DIR)" --output "$(RF_CHECKED_STDIO)"
$(RF_CHECKED_STDIO): rf_checked_stdio_validate
$(RF_CHECKED_STDIO:.c=.obj): $(RF_CHECKED_STDIO)
.PHONY: rf_checked_pbkit_validate
rf_checked_pbkit_validate:
	python3 $(PROJECT_ROOT)/tools/prepare_checked_pbkit.py --nxdk-dir "$(NXDK_DIR)" --output "$(RF_CHECKED_PBKIT)"
$(RF_CHECKED_PBKIT): rf_checked_pbkit_validate
$(RF_CHECKED_PBKIT:.c=.obj): $(RF_CHECKED_PBKIT)
$(RF_CHECKED_PBKIT:.c=.obj): private CFLAGS += -I$(NXDK_DIR)/lib/pbkit
$(PROJECT_ROOT)/src/core/vpp.obj: $(PROJECT_ROOT)/src/platform/xbox/file_io.h
