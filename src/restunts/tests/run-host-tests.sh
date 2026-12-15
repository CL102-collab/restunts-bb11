#!/bin/bash

set -euo pipefail

test_script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
test_source_dir="$test_script_dir/../c"
test_build_dir="$(mktemp -d)"
test_compiler="${CC:-cc}"
test_build_pids=()
test_executables=()
test_names=()

cleanup_test_build_dir() {
    local test_exit_status=$?
    # Background compilers must finish before their output directories disappear.
    trap - EXIT
    local test_pid
    for test_pid in ${test_build_pids[@]+"${test_build_pids[@]}"}; do
        wait "$test_pid" 2>/dev/null || :
    done
    rm -rf -- "$test_build_dir"
    exit "$test_exit_status"
}
trap cleanup_test_build_dir EXIT
trap 'exit 1' HUP INT TERM

test_build_jobs=${RESTUNTS_BUILD_JOBS:-}
if [[ -z "$test_build_jobs" ]]; then
    test_build_jobs=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null ||
        getconf _NPROCESSORS_ONLN 2>/dev/null || printf '%s\n' 1)
fi
if [[ ! "$test_build_jobs" =~ ^[1-9][0-9]*$ ]]; then
    echo "RESTUNTS_BUILD_JOBS must be a positive integer." >&2
    exit 1
fi

# A token pipe keeps every available build slot busy on Bash 3.2 as well as
# newer Bash, without wait -n or platform-specific parallel execution tools.
mkfifo "$test_build_dir/build-slots"
exec 9<> "$test_build_dir/build-slots"

test_compile_flags=(
    -std=c99
    -O2
    -Wall
    -Wextra
    -ffunction-sections
    -fdata-sections
)
case "$(uname -s)" in
    Darwin) test_link_flags=(-Wl,-dead_strip) ;;
    Haiku)
        # Haiku links executables as shared objects; hide unused fixture symbols.
        test_compile_flags+=(-fvisibility=hidden)
        test_link_flags=(-Wl,--gc-sections)
        ;;
    *) test_link_flags=(-Wl,--gc-sections) ;;
esac
# Match CMake's environment flags, including sanitizer instrumentation. Split
# on whitespace without evaluating shell syntax or expanding file patterns.
read -r -a test_extra_compile_flags <<< "${CFLAGS:-}"
read -r -a test_extra_link_flags <<< "${LDFLAGS:-}"
# Bash 3.2 (macOS) treats an empty array expansion as unset with nounset.
if [[ ${#test_extra_compile_flags[@]} -gt 0 ]]; then
    test_compile_flags+=("${test_extra_compile_flags[@]}")
fi
if [[ ${#test_extra_link_flags[@]} -gt 0 ]]; then
    test_link_flags+=("${test_extra_link_flags[@]}")
fi
# Clang (including Apple's compiler) has no GCC maybe-uninitialized warning.
test_uninitialized_flag=-Wno-uninitialized
if "$test_compiler" -Werror -Wno-maybe-uninitialized -x c -fsyntax-only /dev/null 2>/dev/null; then
    test_uninitialized_flag=-Wno-maybe-uninitialized
fi

# Production sources, their functional modules and format hooks form one link unit.
# Keep this mapping explicit; fixtures may include either implementation to
# inspect private helpers, in which case that source must not also be linked.
extended_companions() {
    case "$1" in
        extended_cstrk.c) echo extended/extended_cstrk_horizon.c ;;
        fileio.c) echo extended/extended_fileio.c ;;
        file.c) printf '%s\n' extended/extended_file_dialog.c ../platform/sdl3/car_zip.c ;;
        car_zip.c) echo ../../../third_party/puff/puff.c ;;
        gameinit.c) echo extended/extended_gameinit.c ;;
        gamestep.c) printf '%s\n' extended/extended_gamestep.c extended/extended_checkpoint.c ;;
        trkutil.c|replinit.c|race_resources.c) echo extended/extended_trkutil.c ;;
        race_route.c) echo extended/extended_race_route.c ;;
        track_setup.c) echo extended/extended_track_setup.c ;;
        trackobj.c) echo extended/extended_trackobj.c ;;
        stateply.c) echo extended/extended_stateply.c ;;
        statecrs.c) printf '%s\n' extended/extended_statecrs.c extended/extended_checkpoint.c ;;
        physics_collision.c) echo extended/extended_physics_collision.c ;;
        owoot_route.c) echo extended/extended_owoot_route.c ;;
        owoot_road.c) echo extended/extended_owoot_road.c ;;
        opponent.c|carsetup.c) echo extended/extended_opponent.c ;;
        restunts.c) echo extended/extended_menu_runtime.c ;;
        menu_track.c) printf '%s\n' extended/extended_menu_runtime.c extended/extended_highscore_ui.c ;;
        highscore.c) echo extended/extended_highscore_ui.c ;;
        ui_dialog.c) echo extended/extended_ui_dialog.c ;;
        frame.c)
            if [[ " ${2:-} " == *" -DRESTUNTS_SDL3 "* ]]; then
                echo extended/extended_frame.c
            fi
            ;;
        track_preview.c) echo extended/extended_track_preview.c ;;
        replay_viewer.c) printf '%s\n' extended/extended_replay_ui.c extended/extended_menu_runtime.c ;;
        replay_record.c|race.c) echo extended/extended_replay_ui.c ;;
        ghost.c) echo extended/extended_ghost_runtime.c ;;
    esac
}

small_source_companions() {
    case "$1" in
        frame.c) printf '%s\n' frame/frame_camera.c frame/frame_car.c frame/frame_tiles.c frame/frame_terrain.c frame/frame_objects.c ;;
        extended_frame.c) printf '%s\n' extended/extended_frame_objects.c extended/extended_frame_terrain.c extended/extended_frame_precise.c ;;
        shape3d.c) printf '%s\n' shape3d/shape3d_native.c shape3d/shape3d_queue.c shape3d/shape3d_primitives.c shape3d/shape3d_render.c ;;
        shape3d_prerender.c) printf '%s\n' shape3d/shape3d_polygon.c ;;
        shape3d_lines.c) printf '%s\n' shape3d/shape3d_line_setup.c ;;
        math.c) printf '%s\n' math/math_rectangles.c ;;
        shape3d_hires.c) printf '%s\n' hires/shape3d_hires_draw.c hires/shape3d_hires_shadow_model.c hires/shape3d_hires_shadow.c ;;
        hires.c) printf '%s\n' hires/hires_raster.c hires/hires_composition.c hires/widescreen.c ;;
        shape2d.c) printf '%s\n' shape2d/shape2d_image.c ;;
        shape2d_blit.c) printf '%s\n' shape2d/shape2d_window.c ;;
        trackobj.c) printf '%s\n' track/trackobj_road.c track/trackobj_stunts.c track/trackobj_queries.c ;;
        trackobj_road.c) printf '%s\n' owoot/owoot_road.c ;;
        stateply.c) printf '%s\n' stateply/stateply_motion.c stateply/stateply_contact.c ;;
        extended_physics_collision.c|extended_frame_objects.c) echo extended/extended_pine_trees.c ;;
        extended_trackobj.c) printf '%s\n' extended/extended_trackobj_solids.c ;;
        extended_owoot_route.c) printf '%s\n' extended/extended_owoot_gates.c extended/extended_owoot_jump.c ;;
        highscore.c) printf '%s\n' highscore/highscore_results.c highscore/highscore_results_text.c ;;
        ui_dialog.c) printf '%s\n' ui/ui_file_dialog.c ui/ui_disk_dialog.c ;;
        replay_viewer.c) printf '%s\n' replay/replay_toolbar.c replay/replay_menu.c replay/replay_scrub.c ;;
        menu_track_editor.c) printf '%s\n' menu/menu_track_editor_map.c menu/menu_track_editor_render.c menu/menu_track_editor_input.c ;;
        audio_engine.c) printf '%s\n' audio/audio_channels.c audio/audio_context.c ;;
        fileio.c) printf '%s\n' file_car.c file_decomp.c ;;
        game_input.c) printf '%s\n' game_input_shortcuts.c ;;
        ghost.c) printf '%s\n' ghost/ghost_line.c ;;
        physics_collision.c) printf '%s\n' physics/physics_suspension.c ;;
        restunts.c) printf '%s\n' startup.c ;;
        race.c) printf '%s\n' race/race_rewind.c race/race_presentation.c ;;
    esac
}

hires_source_companions() {
    case "$1" in
        extended_frame.c) printf '%s\n' extended/extended_frame_tiles.c ;;
        extended_frame_objects.c) printf '%s\n' extended/extended_frame_hills.c extended/extended_frame_render_objects.c extended/extended_checkpoint_shape.c ;;
        extended_frame_terrain.c) printf '%s\n' extended/extended_frame_render_terrain.c extended/extended_frame_render_ground.c extended/extended_frame_precise.c ;;
        extended_geometry.c) printf '%s\n' hires/track_geometry.c ;;
        extended_menu_runtime.c) printf '%s\n' hires/track_preview_mode.c ;;
        extended_track_preview.c) printf '%s\n' extended/extended_track_preview_hires.c ;;
        frame.c) printf '%s\n' hires/frame_visibility.c hires/frame_snapshot.c hires/frame_integration.c ;;
        frame_camera.c) printf '%s\n' hires/frame_snapshot.c ;;
        frame_car.c) printf '%s\n' hires/frame_visibility.c hires/frame_car_render.c ;;
        frame_objects.c) printf '%s\n' hires/frame_particles.c ;;
        frame_overlay.c) printf '%s\n' hires/frame_overlay.c ;;
        frame_terrain.c) printf '%s\n' hires/frame_terrain.c ;;
        frame_tiles.c) printf '%s\n' hires/frame_visibility.c hires/frame_scene.c ;;
        game_input.c) printf '%s\n' hires/settings_input.c ;;
        game_input_shortcuts.c) printf '%s\n' hires/settings_input.c ;;
        ghost.c) printf '%s\n' hires/ghost_render.c ;;
        highscore_results.c) printf '%s\n' hires/highscore_animation.c ;;
        intro_render.c) printf '%s\n' hires/intro_presentation.c ;;
        menu_track.c) printf '%s\n' hires/track_menu_preview.c ;;
        menu_background.c) printf '%s\n' hires/menu_artwork.c ;;
        menu_car.c) printf '%s\n' hires/showroom.c ;;
        opponent_animation.c) printf '%s\n' hires/opponent_animation_artwork.c ;;
        opponent_portrait.c) printf '%s\n' hires/opponent_portrait_artwork.c ;;
        race.c) printf '%s\n' hires/race_view.c hires/race_presentation.c ;;
        race_presentation.c) printf '%s\n' hires/race_presentation.c ;;
        shape3d_car.c) printf '%s\n' hires/shape3d_car_ground.c ;;
        shape3d.c) printf '%s\n' hires/shape3d_pipeline.c ;;
        shape3d_queue.c) printf '%s\n' hires/shape3d_queue.c ;;
        shape3d_render.c) printf '%s\n' hires/shape3d_render.c ;;
        skybox.c) printf '%s\n' hires/skybox_scene.c ;;
        startup.c) printf '%s\n' hires/settings_startup.c ;;
        extended_frame_tiles.c) printf '%s\n' numlib.c ;;
        track_preview.c) printf '%s\n' hires/track_preview_scene.c ;;
    esac
}

supersight_source_companions() {
    case "$1" in
        frame.c) printf '%s\n' supersight/frame_visibility.c supersight/frame_integration.c ;;
        frame_car.c) printf '%s\n' supersight/frame_visibility.c ;;
        frame_objects.c) printf '%s\n' supersight/frame_visibility.c ;;
        frame_overlay.c) printf '%s\n' supersight/frame_overlay.c ;;
        frame_terrain.c) printf '%s\n' supersight/frame_terrain.c ;;
        frame_tiles.c) printf '%s\n' supersight/frame_visibility.c supersight/frame_scene.c ;;
        game_input.c|game_input_shortcuts.c) printf '%s\n' supersight/settings.c ;;
        race.c) printf '%s\n' supersight/race_view.c ;;
        track_preview.c) printf '%s\n' supersight/track_preview_scene.c ;;
        extended_geometry.c) printf '%s\n' supersight/track_geometry.c ;;
    esac
}

generic_render_companions() {
    case "$1" in
        frame.c) printf '%s\n' frame/frame_context.c ;;
        frame_camera.c) printf '%s\n' frame/frame_context.c ;;
        frame_car.c) printf '%s\n' frame/frame_context.c ;;
        frame_car_render.c) printf '%s\n' frame/frame_car.c ;;
        frame_objects.c) printf '%s\n' hires/frame_visibility.c frame/frame_context.c ;;
        frame_mph.c) printf '%s\n' frame/frame_camera.c ;;
        frame_overlay.c) printf '%s\n' frame/frame_fps.c frame/frame_mph.c hires/frame_overlay.c ;;
        frame_terrain.c) printf '%s\n' frame/frame_terrain.c ;;
        frame_visibility.c) printf '%s\n' frame/frame_terrain.c ;;
        hires.c) printf '%s\n' video/video_framebuffer.c ;;
        video_framebuffer.c) printf '%s\n' hires/video_framebuffer.c ;;
        showroom.c) printf '%s\n' hires/showroom_presentation.c ;;
    esac
}

extended_folder_companions() {
    case "$1" in
        extended_frame.c) printf '%s\n' extended/extended_frame_tiles.c ;;
        extended_frame_layout.c)
            if [[ " ${2:-} " == *" -DRESTUNTS_SDL3 "* ]]; then
                printf '%s\n' extended/extended_frame.c extended/extended_frame_tiles.c
            fi
            ;;
        extended_frame_objects.c) printf '%s\n' extended/extended_frame_hills.c extended/extended_frame_render_objects.c extended/extended_checkpoint_shape.c ;;
        extended_frame_terrain.c) printf '%s\n' extended/extended_frame_render_terrain.c extended/extended_frame_render_ground.c extended/extended_frame_precise.c ;;
        extended_track_preview.c) printf '%s\n' extended/extended_track_preview_hires.c ;;
        frame_car.c) printf '%s\n' extended/extended_frame_layout.c ;;
        frame_integration.c) printf '%s\n' extended/extended_frame_layout.c ;;
        frame_tiles.c) printf '%s\n' extended/extended_frame_layout.c ;;
        math.c) printf '%s\n' extended/extended_math.c ;;
    esac
}

source_companions() {
    extended_companions "$1" "$2"
    small_source_companions "$1"
    hires_source_companions "$1"
    supersight_source_companions "$1"
    generic_render_companions "$1"
    extended_folder_companions "$1" "$2"
}

queue_host_test() {
    local test_name="$1"
    shift
    # Variants often share a fixture name but use different compiler defines.
    # Keep every invocation separate until serial execution has completed.
    local test_directory="$test_build_dir/${#test_executables[@]}"
    local test_executable="$test_directory/$test_name"
    local test_token
    mkdir -p "$test_directory"
    if [[ "${#test_build_pids[@]}" -ge "$test_build_jobs" ]]; then
        IFS= read -r -n 1 -u 9 test_token
    fi
    echo "Building $test_name"
    (
        trap 'test_compile_status=$?; printf . >&9; exit "$test_compile_status"' EXIT
        "$test_compiler" "${test_compile_flags[@]}" "$@" -o "$test_executable"
    ) > "$test_directory/build.log" 2>&1 &
    test_build_pids+=("$!")
    test_executables+=("$test_executable")
    test_names+=("$test_name")
}

run_host_test() {
    local test_name="$1"
    local source_file="$2"
    shift 2
    local fixture="$test_script_dir/$test_name.c"
    local source
    local companion
    local included
    local included_sources
    local companions
    local known_sources=" $source_file $* "
    local sources=("$source_file" "$@")
    # Collect producer output synchronously so source discovery does not rely
    # on background process-substitution pipes on native test hosts.
    included_sources=$(sed -n -e 's|^#include "../c/\([^" ]*\.c\)".*|\1|p' \
        -e 's|^#define [A-Z_]*SOURCE "../c/\([^" ]*\.c\)".*|\1|p' "$fixture")
    while IFS= read -r included; do
        [[ -n "$included" ]] || continue
        known_sources="$known_sources $included "
        sources+=("$included")
    done <<< "$included_sources"
    local extra_sources=()
    local source_index=0
    while [[ "$source_index" -lt "${#sources[@]}" ]]; do
        source="${sources[$source_index]}"
        source_index=$((source_index + 1))
        companions=$(source_companions "${source##*/}" "$*")
        while IFS= read -r companion; do
            [[ -n "$companion" ]] || continue
            if [[ "$known_sources" != *"/$companion "* &&
                  "$known_sources" != *" $companion "* ]]; then
                extra_sources+=("$test_source_dir/$companion")
                sources+=("$companion")
                known_sources="$known_sources $companion "
            fi
        done <<< "$companions"
    done

    # Place per-test libraries after the fixture and discovered sources so
    # linkers using --as-needed keep libraries that satisfy those objects.
    queue_host_test "$test_name" \
        "$fixture" "$test_source_dir/$source_file" \
        ${extra_sources[@]+"${extra_sources[@]}"} \
        "$@" "${test_link_flags[@]}"
}

run_host_test test-amiga-endian shape2d/shape2d.c \
    "$test_source_dir/shape2d/shape2d_blit.c" "$test_source_dir/shape3d/shape3d.c" \
    "$test_source_dir/audio/audio_engine.c" \
    -DRESTUNTS_AMIGA -Wno-pointer-sign -Wno-unused-variable -Wno-sign-compare
run_host_test test-amiga-display ../platform/amiga/display.c
# This fixture includes ghost/ghost.c to exercise its private fixed-point helpers.
queue_host_test test-amiga-ghost-line -DRESTUNTS_AMIGA -Wno-pointer-sign \
    "$test_script_dir/test-amiga-ghost-line.c" \
    "${test_link_flags[@]}" -lm
run_host_test test-amiga-decompression fileio.c -DRESTUNTS_AMIGA -Wno-pointer-sign
run_host_test test-amiga-rle shape2d/shape2d.c "$test_source_dir/shape2d/shape2d_blit.c" \
    -DRESTUNTS_AMIGA -Wno-pointer-sign -Wno-unused-variable
run_host_test test-amiga-unflip shape2d/shape2d.c "$test_source_dir/resource.c" \
    -DRESTUNTS_AMIGA -Wno-pointer-sign -Wno-unused-variable
run_host_test test-audio-engine legacy.c -Wno-unused-variable -Wno-sign-compare
# Exercise shared SDL3 impact feedback on desktop and Android with a stubbed callback.
run_host_test test-audio-engine legacy.c -DRESTUNTS_SDL3 -Wno-unused-variable -Wno-sign-compare
run_host_test test-audio-engine legacy.c -DRESTUNTS_SDL3 -D__ANDROID__ \
    -Wno-unused-variable -Wno-sign-compare
run_host_test test-audio-car legacy.c \
    "$test_source_dir/math/math.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/headless/headless_data.c" -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-audio-sequence legacy.c -Wno-sign-compare
run_host_test test-audio-resources legacy.c "$test_source_dir/resource.c" -Wno-pointer-sign
run_host_test test-race-flow legacy.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-race-rewind legacy.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-race-frames legacy.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-car-menu menu/menu_car.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-car-menu menu/menu_car.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-car-speed statecar.c \
    "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" "$test_source_dir/strlib.c"
run_host_test test-crash-state statecrs.c "$test_source_dir/legacy.c" -DRESTUNTS_HEADLESS
run_host_test test-collision-interpolation physics/physics_collision.c \
    "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" "$test_source_dir/strlib.c"
run_host_test test-command-line command_line.c \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"'
run_host_test test-command-line command_line.c -DRESTUNTS_AMIGA \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"'
run_host_test test-command-line command_line.c -DRESTUNTS_DOS16 -DRESTUNTS_FULL \
    -Dfar= -Dhuge= \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"'
run_host_test test-command-line command_line.c -DRESTUNTS_SDL3 \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"'
run_host_test test-command-line command_line.c -DRESTUNTS_SDL3 -D__ANDROID__ \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"'
run_host_test test-command-line command_line.c -DRESTUNTS_SDL3 -D__EMSCRIPTEN__ \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"'
run_host_test test-command-line command_line.c -DRESTUNTS_SDL3 -D__DJGPP__ \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"'
run_host_test test-command-line command_line.c \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"' \
    -DCOMMAND_LINE_TEST_VERSION='"Version source-archive (Feb 12 1991)"'
run_host_test test-startup math/math.c "$test_source_dir/owoot/owoot.c" "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/car/carsetup.c" \
    "$test_source_dir/statecar.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/physics/physics_grip.c" \
    "$test_source_dir/race/race_route.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-startup math/math.c -DRESTUNTS_AMIGA "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/owoot/owoot.c" "$test_source_dir/car/carsetup.c" \
    "$test_source_dir/statecar.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/physics/physics_grip.c" \
    "$test_source_dir/race/race_route.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-startup math/math.c -DRESTUNTS_SDL3 "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/controller_bindings.c" \
    "$test_source_dir/car/carsetup.c" "$test_source_dir/extended/extended_validation.c" \
    "$test_source_dir/hires/frame_adaptive.c" "$test_source_dir/owoot/owoot.c" \
    "$test_source_dir/statecar.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/physics/physics_grip.c" \
    "$test_source_dir/race/race_route.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-startup math/math.c -DRESTUNTS_SDL3 -D__ANDROID__ "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/car/carsetup.c" "$test_source_dir/extended/extended_validation.c" \
    "$test_source_dir/hires/frame_adaptive.c" "$test_source_dir/owoot/owoot.c" \
    "$test_source_dir/statecar.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/physics/physics_grip.c" \
    "$test_source_dir/race/race_route.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-startup math/math.c -DRESTUNTS_SDL3 -D__EMSCRIPTEN__ "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/controller_bindings.c" \
    "$test_source_dir/car/carsetup.c" "$test_source_dir/extended/extended_validation.c" \
    "$test_source_dir/hires/frame_adaptive.c" "$test_source_dir/owoot/owoot.c" \
    "$test_source_dir/statecar.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/physics/physics_grip.c" \
    "$test_source_dir/race/race_route.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-startup math/math.c -DRESTUNTS_SDL3 -D__DJGPP__ "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/car/carsetup.c" "$test_source_dir/extended/extended_validation.c" \
    "$test_source_dir/hires/frame_adaptive.c" "$test_source_dir/owoot/owoot.c" \
    "$test_source_dir/statecar.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/physics/physics_grip.c" \
    "$test_source_dir/race/race_route.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-credits legacy.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    "$test_source_dir/headless/headless_data.c" -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-credits legacy.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    "$test_source_dir/headless/headless_data.c" -DRESTUNTS_SDL3 \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-modal-dialogs menu/menu_options.c \
    "$test_source_dir/ui/ui_dialog.c" "$test_source_dir/legacy.c" \
    -DRESTUNTS_GIT_HASH='"0123456"' -Wno-pointer-sign
run_host_test test-dashboard dashboard.c \
    "$test_source_dir/simd.c" "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-frame-render math/math.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/heapsort.c" "$test_source_dir/trkutil.c" \
    -Wno-pointer-sign -Wno-sign-compare -Wno-missing-field-initializers "$test_uninitialized_flag" \
    -Wno-missing-braces
run_host_test test-frame-render math/math.c -DRESTUNTS_SDL3 \
    "$test_source_dir/hires/frame_adaptive.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/heapsort.c" "$test_source_dir/trkutil.c" \
    -Wno-pointer-sign -Wno-sign-compare -Wno-missing-field-initializers "$test_uninitialized_flag" \
    -Wno-missing-braces
run_host_test test-frame-overlay frame/frame_overlay.c \
    "$test_source_dir/strlib.c" \
    "$test_source_dir/shape3d/shape3d.c" "$test_source_dir/shape3d/shape3d_prerender.c" \
    "$test_source_dir/shape3d/shape3d_lines.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/headless/headless_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-frame-overlay frame/frame_overlay.c -DRESTUNTS_SDL3 \
    "$test_source_dir/strlib.c" \
    "$test_source_dir/shape3d/shape3d.c" "$test_source_dir/shape3d/shape3d_prerender.c" \
    "$test_source_dir/shape3d/shape3d_lines.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/headless/headless_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-frame-adaptive hires/frame_adaptive.c
run_host_test test-widescreen hires/widescreen.c \
    "$test_source_dir/hires/hires.c" "$test_source_dir/../platform/sdl3/memory.c" \
    -DRESTUNTS_SDL3
run_host_test test-frame-interpolation hires/frame_interpolation.c
run_host_test test-intro-preview intro_render.c \
    "$test_source_dir/track/track_preview.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" "$test_source_dir/trkutil.c" \
    -DRESTUNTS_FULL -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers
run_host_test test-intro-preview intro_render.c \
    "$test_source_dir/track/track_preview.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" "$test_source_dir/trkutil.c" \
    "$test_source_dir/extended/extended_track_preview.c" \
    -DRESTUNTS_FULL -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers
run_host_test test-extended-preview track/track_preview.c \
    "$test_source_dir/extended/extended_track_preview.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/headless/headless_trackdata.c" "$test_source_dir/math/math.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/trkutil.c" \
    -DRESTUNTS_FULL -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers
run_host_test test-end-hiscore highscore/highscore.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-end-hiscore highscore/highscore.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-car-resource-paths fileio.c \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/memmgr.c" \
    "$test_source_dir/../platform/sdl3/file.c" "$test_source_dir/../platform/sdl3/memory.c" \
    -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS -DRESTUNTS_CAR_DIRECTORY='"../Bundled"' \
    -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers
run_host_test test-car-zip fileio.c \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/memmgr.c" \
    "$test_source_dir/../platform/sdl3/file.c" "$test_source_dir/../platform/sdl3/memory.c" \
    -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS -DRESTUNTS_CAR_DIRECTORY='"../Bundled"' \
    -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers
run_host_test test-track-resource-paths fileio.c \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/memmgr.c" \
    "$test_source_dir/../platform/sdl3/file.c" "$test_source_dir/../platform/sdl3/memory.c" \
    -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS -DRESTUNTS_TRACK_DIRECTORY='"../Bundled"' \
    -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers
run_host_test test-file-decompression fileio.c "$test_source_dir/resource.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" \
    -DRESTUNTS_HEADLESS -Wno-pointer-sign
run_host_test test-file-write fileio.c \
    -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS -Wno-pointer-sign
run_host_test test-file-write fileio.c \
    -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS -D__ANDROID__ -Wno-pointer-sign
run_host_test test-fatal-format legacy.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    "$test_source_dir/headless/headless_data.c" -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-gamestate-serialization stateio.c
run_host_test test-ghost ghost/ghost.c \
    "$test_source_dir/replay/replay.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/legacy.c" -Wno-pointer-sign
run_host_test test-ghost ghost/ghost.c \
    "$test_source_dir/replay/replay.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/hires/frame_interpolation.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign
run_host_test test-grip physics/physics_grip.c \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" -Wno-sign-compare
run_host_test test-legacy-semantics legacy.c
run_host_test test-line-prepare shape3d/shape3d_lines.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-field-initializers
run_host_test test-matrix-semantics math/math.c
run_host_test test-math-boundaries math/math.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c"
run_host_test test-simulation-setup gameinit.c "$test_source_dir/owoot/owoot.c" \
    "$test_source_dir/gamestep.c" "$test_source_dir/car/carsetup.c" \
    "$test_source_dir/math/math.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/legacy.c" -Wno-pointer-sign -Wno-sign-compare
run_host_test test-penalty-routing race/race_route.c "$test_source_dir/strlib.c" -Wno-sign-compare
run_host_test test-wheel-suspension physics/physics_collision.c
run_host_test test-car-adhesion physics/physics_collision.c \
    "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" "$test_source_dir/owoot/owoot_road.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/headless/headless_trackdata.c" "$test_source_dir/math/math.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/trkutil.c" \
    "$test_source_dir/resource.c" "$test_source_dir/physics/physics_grip.c" \
    -DRESTUNTS_HEADLESS -Wno-pointer-sign -Wno-sign-compare -Wno-missing-braces
run_host_test test-player-motion legacy.c \
    "$test_source_dir/physics/physics_grip.c" "$test_source_dir/physics/physics_collision.c" \
    "$test_source_dir/strlib.c" -Wno-sign-compare
run_host_test test-route-points opponent/opponent.c "$test_source_dir/trkutil.c" -Wno-missing-braces
run_host_test test-genghost-steering opponent/opponent.c \
    "$test_source_dir/../genghost/extended_routes.c" \
    "$test_source_dir/../genghost/extended_checkpoints.c" -DRESTUNTS_SDL3 -DRESTUNTS_EXTENDED_REPLAY -lm
run_host_test test-memmgr-cache memmgr.c \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-braces -Wno-missing-field-initializers
run_host_test test-opponent-route car/carsetup.c \
    "$test_source_dir/resource.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-opponent-route car/carsetup.c \
    "$test_source_dir/resource.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/legacy.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-opponent-tick opponent/opponent.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/trkutil.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    -Wno-missing-braces
run_host_test test-pixldump-murmur3 ../pixldump/murmur3.c
run_host_test test-pixldump-playback legacy.c -I"$test_source_dir" \
    "$test_source_dir/strlib.c" "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" \
    -Wno-pointer-sign -Wno-sign-compare -Wno-missing-field-initializers
run_host_test test-polygon-edges shape3d/shape3d_prerender.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-field-initializers
run_host_test test-input-record legacy.c "$test_source_dir/opponent/opponent.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers "$test_uninitialized_flag"
run_host_test test-input-record legacy.c "$test_source_dir/opponent/opponent.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" \
    -DRESTUNTS_AMIGA -Wno-pointer-sign -Wno-missing-field-initializers "$test_uninitialized_flag"
run_host_test test-input-record legacy.c "$test_source_dir/opponent/opponent.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/hires/frame_adaptive.c" -DRESTUNTS_SDL3 \
    -Wno-pointer-sign -Wno-missing-field-initializers "$test_uninitialized_flag"
run_host_test test-replay-menu replay/replay.c \
    "$test_source_dir/legacy.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-replay-menu replay/replay.c \
    "$test_source_dir/legacy.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    -DRESTUNTS_AMIGA -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-replay-menu replay/replay.c \
    "$test_source_dir/legacy.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-replay-controls legacy.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" "$test_source_dir/math/math.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-replay-controls legacy.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/data/full_data.c" "$test_source_dir/math/math.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-replay-serialization replay/replay.c
run_host_test test-cstrk extended/extended_cstrk.c
run_host_test test-extended-checkpoint extended/extended_checkpoint.c \
    "$test_source_dir/extended/extended_cstrk.c" -DRESTUNTS_SDL3
run_host_test test-checkpoint-shape extended/extended_checkpoint_shape.c
run_host_test test-cshig extended/extended_cshig.c "$test_source_dir/extended/extended_cstrk.c"
run_host_test test-sdl3-file-replace ../platform/sdl3/file.c \
    -DRESTUNTS_SDL3 -D__EMSCRIPTEN__ -I"$test_script_dir/stubs" -Wno-pointer-sign
run_host_test test-extended-hiscore-ui legacy.c -DRESTUNTS_SDL3 \
    -Wno-pointer-sign -Wno-unused-variable
run_host_test test-extended-validation extended/extended_validation.c
run_host_test test-extended-race-start extended/extended_validation.c -DRESTUNTS_SDL3 \
    -Wno-pointer-sign -Wno-unused-variable
run_host_test test-replay-version-warning fileio.c "$test_source_dir/strlib.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign
run_host_test test-replay-version-warning fileio.c "$test_source_dir/strlib.c" \
    -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS -Wno-pointer-sign
run_host_test test-driving-rules driving_rules.c \
    "$test_source_dir/statecar.c" "$test_source_dir/physics/physics_collision.c" \
    "$test_source_dir/physics/physics_grip.c" "$test_source_dir/race/race_route.c" \
    "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" "$test_source_dir/owoot/owoot.c" "$test_source_dir/strlib.c" \
    -Wno-pointer-sign -Wno-sign-compare -Wno-missing-braces
run_host_test test-csrpl extended/extended_csrpl.c "$test_source_dir/extended/extended_cstrk.c" \
    "$test_source_dir/extended/extended_replay.c"
run_host_test test-extended-replay-runtime extended/extended_replay_runtime.c \
    "$test_source_dir/extended/extended_replay.c" "$test_source_dir/extended/extended_replay_ui.c" \
    "$test_source_dir/ui/ui_text.c" "$test_source_dir/legacy.c" -DRESTUNTS_SDL3 -Wno-pointer-sign
run_host_test test-resource-lookup resource.c
run_host_test test-shape2d-memory shape2d/shape2d_resources.c \
    "$test_source_dir/memmgr.c" "$test_source_dir/resource.c" "$test_source_dir/shape2d/shape2d.c" \
    "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" \
    -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-shape2d-render shape2d/shape2d.c \
    "$test_source_dir/shape2d/shape2d_blit.c" "$test_source_dir/shape2d/shape2d_resources.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/resource.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-braces -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-video-pages video/video_pages.c -DRESTUNTS_VGA_TEST
run_host_test test-shape2d-planar shape2d/shape2d.c \
    "$test_source_dir/shape2d/shape2d_blit.c" "$test_source_dir/shape2d/shape2d_resources.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/resource.c" "$test_source_dir/legacy.c" \
    -DRESTUNTS_VGA_TEST -Wno-pointer-sign -Wno-missing-braces \
    -Wno-missing-field-initializers -Wno-unused-variable
run_host_test test-shape3d-raster shape3d/shape3d_prerender.c \
    "$test_source_dir/shape3d/shape3d_lines.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_tables.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-field-initializers
run_host_test test-shape3d-queue shape3d/shape3d.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-field-initializers
run_host_test test-shape3d-materials shape3d/shape3d.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-field-initializers
run_host_test test-shape3d-vertices shape3d/shape3d.c \
    -Wno-pointer-sign -Wno-unused-variable
run_host_test test-car-grounding legacy.c -DRESTUNTS_SDL3 -Wno-pointer-sign -lm
run_host_test test-car-shape-lifetime shape3d/shape3d_car.c \
    "$test_source_dir/owoot/owoot.c" "$test_source_dir/owoot/owoot_wheels.c" \
    "$test_source_dir/shape3d/shape3d_resources.c" "$test_source_dir/shape3d/shape3d.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-field-initializers
run_host_test test-skybox-render skybox.c \
    "$test_source_dir/shape3d/shape3d.c" "$test_source_dir/shape3d/shape3d_lines.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-unused-variable -Wno-missing-field-initializers
run_host_test test-simd-decoding simd.c
run_host_test test-editor-boundaries legacy.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-missing-braces
run_host_test test-menu-main menu/menu_main.c "$test_source_dir/legacy.c" -Wno-pointer-sign
run_host_test test-menu-main menu/menu_main.c "$test_source_dir/legacy.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign
run_host_test test-menu-options menu/menu_options.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"' \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-menu-options menu/menu_options.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -DRESTUNTS_SDL3 \
    -DRESTUNTS_GIT_HASH='"0123456789abcdef0123456789abcdef01234567"' \
    -DRESTUNTS_BUILD_DATE='"Feb 12 1991"' \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-menu-navigation menu/menu_opponent.c \
    "$test_source_dir/menu/menu_track.c" "$test_source_dir/legacy.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    "$test_source_dir/headless/headless_data.c" -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-menu-navigation menu/menu_opponent.c \
    "$test_source_dir/menu/menu_track.c" "$test_source_dir/legacy.c" \
    "$test_source_dir/data/full_data.c" "$test_source_dir/data/full_strings.c" \
    "$test_source_dir/headless/headless_data.c" -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-opponent-menu menu/menu_opponent.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-opponent-menu menu/menu_opponent.c \
    "$test_source_dir/legacy.c" "$test_source_dir/data/full_data.c" \
    "$test_source_dir/data/full_strings.c" "$test_source_dir/headless/headless_data.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-field-initializers
run_host_test test-track-editor legacy.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/data/full_data.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers -Wno-missing-braces
run_host_test test-track-object track/trackobj.c "$test_source_dir/extended/extended_roll_ramp.c" "$test_source_dir/owoot/owoot_road.c" \
    "$test_source_dir/strlib.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" "$test_source_dir/trkutil.c" \
    -Wno-missing-braces
run_host_test test-body-plane-collision physics/physics_collision.c \
    "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" "$test_source_dir/owoot/owoot_road.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/headless/headless_trackdata.c" "$test_source_dir/math/math.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/trkutil.c" \
    -Wno-missing-braces
run_host_test test-underside-collision physics/physics_collision.c \
    "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" "$test_source_dir/owoot/owoot_road.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/headless/headless_trackdata.c" "$test_source_dir/math/math.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/trkutil.c" \
    -Wno-missing-braces
run_host_test test-wall-span-collision physics/physics_collision.c \
    "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" "$test_source_dir/owoot/owoot_road.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/headless/headless_trackdata.c" "$test_source_dir/math/math.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/trkutil.c" \
    -Wno-missing-braces
run_host_test test-solid-obstacle-collision physics/physics_collision.c \
    "$test_source_dir/track/trackobj.c" "$test_source_dir/extended/extended_roll_ramp.c" "$test_source_dir/owoot/owoot_road.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/headless/headless_trackdata.c" "$test_source_dir/math/math.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" "$test_source_dir/trkutil.c" \
    -Wno-missing-braces
run_host_test test-track-collision-boundaries physics/physics_collision.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/trkutil.c" -Wno-missing-braces
run_host_test test-track-setup track/track_setup.c \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/trkutil.c" "$test_source_dir/opponent/opponent.c" "$test_source_dir/legacy.c" \
    -Wno-missing-braces -Wno-type-limits -Wno-pointer-sign -Wno-unused-variable \
    "$test_uninitialized_flag"
run_host_test test-extended-lap-routes extended/extended_track.c \
    "$test_source_dir/track/track_setup.c" "$test_source_dir/extended/extended_cstrk.c" \
    "$test_source_dir/extended/extended_geometry.c" "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/replinit.c" "$test_source_dir/trkutil.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/headless/headless_trackdata.c" \
    "$test_source_dir/legacy.c" "$test_source_dir/opponent/opponent.c" "$test_source_dir/math/math.c" \
    -DRESTUNTS_SDL3 -Wno-pointer-sign -Wno-missing-braces -Wno-type-limits -Wno-unused-variable
run_host_test test-track-resource-decoding track/trackres.c
run_host_test test-ui-file-input ui/ui_dialog.c \
    "$test_source_dir/ui/ui_input.c" "$test_source_dir/legacy.c" \
    "$test_source_dir/strlib.c" "$test_source_dir/resource.c" -Wno-pointer-sign
run_host_test test-ui-file-input ui/ui_dialog.c \
    "$test_source_dir/ui/ui_input.c" "$test_source_dir/legacy.c" \
    "$test_source_dir/strlib.c" "$test_source_dir/resource.c" -D__EMSCRIPTEN__ -Wno-pointer-sign
run_host_test test-ui-dialog ui/ui_dialog.c "$test_source_dir/legacy.c" -Wno-pointer-sign
run_host_test test-ui-dialog ui/ui_dialog.c "$test_source_dir/legacy.c" -DRESTUNTS_AMIGA -Wno-pointer-sign
run_host_test test-ui-dialog ui/ui_dialog.c "$test_source_dir/legacy.c" \
    -D__ANDROID__ -Wno-pointer-sign

run_host_test test-gameplay-residue gamestep.c \
    "$test_source_dir/state.c" "$test_source_dir/race/race_route.c" \
    "$test_source_dir/physics/physics_grip.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/headless/headless_trackdata.c" "$test_source_dir/math/math.c" \
    "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-sign-compare -Wno-missing-braces

run_host_test test-pixldump-legacy-context ../pixldump/legacy_context.c
run_host_test test-pixldump-native-context legacy.c

run_host_test test-shape3d-render-residue shape3d/shape3d.c \
    "$test_source_dir/data/full_data.c" "$test_source_dir/headless/headless_data.c" \
    "$test_source_dir/physics/physics_collision.c" "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" \
    -Wno-pointer-sign -Wno-missing-field-initializers

run_host_test test-owoot math/math.c \
    "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" \
    "$test_source_dir/headless/headless_data.c" -Wno-pointer-sign -Wno-missing-field-initializers

run_host_test test-owoot-road legacy.c
run_host_test test-owoot-route owoot/owoot_route.c "$test_source_dir/owoot/owoot_road.c"
run_host_test test-roll-ramp-motion legacy.c "$test_source_dir/math/math.c" \
    "$test_source_dir/headless/headless_data.c" -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS \
    -Wno-missing-field-initializers
run_host_test test-extended-native-response physics/physics_collision.c "$test_source_dir/extended/extended_roll_ramp.c" \
    "$test_source_dir/headless/headless_data.c" "$test_source_dir/extended/extended_geometry.c" \
    "$test_source_dir/extended/extended_cstrk.c" \
    "$test_source_dir/trkutil.c" \
    "$test_source_dir/math/math.c" "$test_source_dir/legacy.c" "$test_source_dir/strlib.c" \
    -DRESTUNTS_SDL3 -DRESTUNTS_HEADLESS -Wno-pointer-sign -Wno-missing-field-initializers

run_host_test test-repldump-owoot legacy.c "$test_source_dir/strlib.c" "$test_source_dir/ui/ui_text.c" \
    -I"$test_source_dir" -Wno-pointer-sign -Wno-sign-compare

# Build all fixtures before running any: a compiler failure must not execute a
# partial suite. Preserve declaration order for fixtures that use shared paths.
test_build_status=0
for ((test_index = 0; test_index < ${#test_build_pids[@]}; test_index++)); do
    if wait "${test_build_pids[$test_index]}"; then
        :
    else
        test_compile_status=$?
        if [[ "$test_build_status" -eq 0 ]]; then
            test_build_status=$test_compile_status
        fi
    fi
    cat "${test_executables[$test_index]%/*}/build.log"
done
if [[ "$test_build_status" -ne 0 ]]; then
    exit "$test_build_status"
fi
exec 9>&-
for ((test_index = 0; test_index < ${#test_executables[@]}; test_index++)); do
    echo "Running ${test_names[$test_index]}"
    "${test_executables[$test_index]}"
done
echo "All host regression tests passed."
