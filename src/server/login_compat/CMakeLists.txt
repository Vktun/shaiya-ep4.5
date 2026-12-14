cmake_minimum_required(VERSION 3.20)
project(Ep45ReferenceLogin LANGUAGES CXX)
option(EP45_AUTHORIZED_REFERENCE "I have permission to build and use the pinned reference" OFF)
if(NOT EP45_AUTHORIZED_REFERENCE)
    message(FATAL_ERROR "Reference use requires authorization; see docs/ep45-login-compat.md")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(REFERENCE "${REPO_ROOT}/references/core/Eternity")
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${REFERENCE}" rev-parse HEAD
    RESULT_VARIABLE REF_RESULT OUTPUT_VARIABLE REF_SHA OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT REF_RESULT EQUAL 0 OR NOT REF_SHA STREQUAL "9388749c5ceade45b2bf53ed12ec21dd8ad56579")
    message(FATAL_ERROR "Expected the pinned Eternity submodule")
endif()
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${REFERENCE}" status --porcelain --untracked-files=no
    RESULT_VARIABLE STATUS_RESULT OUTPUT_VARIABLE REF_STATUS OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT STATUS_RESULT EQUAL 0 OR NOT REF_STATUS STREQUAL "")
    message(FATAL_ERROR "Reference has tracked modifications")
endif()
set(BUILD_TESTING OFF CACHE BOOL "Build only login compatibility targets" FORCE)
add_subdirectory(../auth ep45-auth)
add_subdirectory(../runtime ep45-runtime)
add_subdirectory("${REFERENCE}" eternity EXCLUDE_FROM_ALL)
add_executable(ep45-login-probe main.cpp)
target_link_libraries(ep45-login-probe PRIVATE ep45-auth ep45-runtime eternity_login eternity_world eternity_game eternity_storage)
target_compile_options(ep45-login-probe PRIVATE -Wall -Wextra -Wpedantic)

add_library(ep45-map-bootstrap STATIC map_bootstrap.cpp)
target_include_directories(ep45-map-bootstrap PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ep45-map-bootstrap PUBLIC eternity_game)
target_compile_options(ep45-map-bootstrap PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(ep45-login-probe PRIVATE ep45-map-bootstrap)
add_executable(ep45-map-check map_check_main.cpp)
target_link_libraries(ep45-map-check PRIVATE ep45-map-bootstrap)

add_executable(ep45-character-check character_check_main.cpp character_restore_check.cpp)
target_link_libraries(ep45-character-check PRIVATE ep45-map-bootstrap eternity_game eternity_storage)
target_compile_options(ep45-character-check PRIVATE -Wall -Wextra -Wpedantic)

# Actual world composition, compiled explicitly by the authorized workflow.
add_library(ep45-live-world STATIC world_host.cpp world_resources.cpp rebirth_binding.cpp player_lifecycle_binding.cpp mob_attack_binding.cpp mob_phase_binding.cpp live_world_binding.cpp live_world_lifecycle.cpp zone_object_services.cpp mob_runtime_owner.cpp actor_scene_binding.cpp zone_entry_binding.cpp zone_selector.cpp world_schedule.cpp movement_binding.cpp save_binding.cpp combat_zone_binding.cpp combat_runtime.cpp skill_learn_binding.cpp skill_effect_binding.cpp)
target_include_directories(ep45-live-world PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ep45-live-world PUBLIC ep45-runtime ep45-recovery eternity_login eternity_world eternity_game eternity_storage)
target_compile_options(ep45-live-world PRIVATE -Wall -Wextra -Wpedantic)

add_executable(ep45-zone-objects-test zone_object_services_test.cpp)
target_link_libraries(ep45-zone-objects-test PRIVATE ep45-live-world)

add_executable(ep45-mob-runtime-test mob_runtime_owner_test.cpp)
target_link_libraries(ep45-mob-runtime-test PRIVATE ep45-live-world)

add_executable(ep45-zone-entry-view-test zone_entry_view_test.cpp)
target_link_libraries(ep45-zone-entry-view-test PRIVATE ep45-live-world)

# Pull in EVERY object of the adapter archive, not just members referenced by
# individual fixtures. Linux/GNU-compatible linker; no SQL or game resources.
add_executable(ep45-world-link-check world_link_check.cpp)
target_link_libraries(ep45-world-link-check PRIVATE
    "-Wl,--whole-archive" ep45-live-world "-Wl,--no-whole-archive")

# Test-only peer helpers are borrowed from the pinned reference, not copied.
add_executable(ep45-login-tcp-smoke login_tcp_smoke.cpp)
target_include_directories(ep45-login-tcp-smoke PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-login-tcp-smoke PRIVATE ep45-auth eternity_login)

add_executable(ep45-world-handoff-smoke world_handoff_smoke.cpp)
target_include_directories(ep45-world-handoff-smoke PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-world-handoff-smoke PRIVATE ep45-auth eternity_login eternity_world eternity_game)

add_executable(ep45-creation-check creation_check_main.cpp)
target_link_libraries(ep45-creation-check PRIVATE ep45-map-bootstrap eternity_game eternity_storage)
target_compile_options(ep45-creation-check PRIVATE -Wall -Wextra -Wpedantic)

add_executable(ep45-character-restore-check-test character_restore_check_test.cpp character_restore_check.cpp)
target_link_libraries(ep45-character-restore-check-test PRIVATE eternity_game eternity_storage)

add_executable(ep45-actor-effect-restore-test actor_effect_restore_test.cpp)
target_link_libraries(ep45-actor-effect-restore-test PRIVATE eternity_game eternity_storage)

add_executable(ep45-instance-wait-test instance_wait_test.cpp)
target_link_libraries(ep45-instance-wait-test PRIVATE ep45-live-world)

# Reuse the pinned upstream combat regression only in the authorized build.
add_executable(ep45-reference-combat-scheduler-test "${REFERENCE}/tests/vertical_combat_scheduler_unit.cpp")
target_include_directories(ep45-reference-combat-scheduler-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-combat-scheduler-test PRIVATE eternity_game)

foreach(combat_case IN ITEMS vertical_combat_hit vertical_combat_live_damage vertical_combat_retarget mob_death)
    add_executable(ep45-reference-${combat_case}-test "${REFERENCE}/tests/${combat_case}_unit.cpp")
    target_include_directories(ep45-reference-${combat_case}-test PRIVATE "${REFERENCE}/tests")
    target_link_libraries(ep45-reference-${combat_case}-test PRIVATE eternity_game)
endforeach()

add_executable(ep45-reference-experience_award-test "${REFERENCE}/tests/experience_award_unit.cpp")
target_include_directories(ep45-reference-experience_award-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-experience_award-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_quests-test "${REFERENCE}/tests/mob_quests_unit.cpp")
target_include_directories(ep45-reference-mob_quests-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_quests-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_quests-test "${REFERENCE}/tests/vertical_quests_unit.cpp")
target_include_directories(ep45-reference-vertical_quests-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_quests-test PRIVATE eternity_quest_start_items_actor eternity_world)

add_executable(ep45-reference-mob_drops_range_delivery-test "${REFERENCE}/tests/mob_drops_range_delivery_unit.cpp")
target_include_directories(ep45-reference-mob_drops_range_delivery-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_drops_range_delivery-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_drops_delivery_bridge-test "${REFERENCE}/tests/mob_drops_delivery_bridge_unit.cpp")
target_include_directories(ep45-reference-mob_drops_delivery_bridge-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_drops_delivery_bridge-test PRIVATE eternity_game)

add_executable(ep45-reference-zone_mob_deaths-test "${REFERENCE}/tests/zone_mob_deaths_unit.cpp")
target_include_directories(ep45-reference-zone_mob_deaths-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-zone_mob_deaths-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_drops_catalog-test "${REFERENCE}/tests/mob_drops_catalog_unit.cpp")
target_link_libraries(ep45-reference-mob_drops_catalog-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_drops_sequence-test "${REFERENCE}/tests/mob_drops_sequence_unit.cpp")
target_link_libraries(ep45-reference-mob_drops_sequence-test PRIVATE eternity_game)

# Original inventory, pickup and DB bag boundary regressions.
foreach(inventory_case IN ITEMS inventory item_pick vertical_inventory)
    add_executable(ep45-reference-${inventory_case}-test "${REFERENCE}/tests/${inventory_case}_unit.cpp")
    target_include_directories(ep45-reference-${inventory_case}-test PRIVATE "${REFERENCE}/tests")
    target_link_libraries(ep45-reference-${inventory_case}-test PRIVATE eternity_game)
endforeach()

add_executable(ep45-reference-item_ids-test "${REFERENCE}/tests/item_ids_unit.cpp")
target_include_directories(ep45-reference-item_ids-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-item_ids-test PRIVATE eternity_game)

add_executable(ep45-reference-inventory_save-test "${REFERENCE}/tests/inventory_save_unit.cpp")
target_include_directories(ep45-reference-inventory_save-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-inventory_save-test PRIVATE eternity_game)

add_executable(ep45-reference-inventory_replica_flow-test "${REFERENCE}/tests/inventory_replica_flow_unit.cpp")
target_include_directories(ep45-reference-inventory_replica_flow-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-inventory_replica_flow-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_world_inventory_session-test "${REFERENCE}/tests/vertical_world_inventory_session_unit.cpp")
target_include_directories(ep45-reference-vertical_world_inventory_session-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_world_inventory_session-test PRIVATE eternity_world eternity_quest_start_items_actor)

add_executable(ep45-reference-vertical_world_inventory_quest-test "${REFERENCE}/tests/vertical_world_inventory_quest_unit.cpp")
target_include_directories(ep45-reference-vertical_world_inventory_quest-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_world_inventory_quest-test PRIVATE eternity_world eternity_quest_start_items_actor)

# Equipment borrow integration and original equipment/durability oracles.
add_executable(ep45-skill-equipment-binding-test skill_equipment_binding_test.cpp)
target_include_directories(ep45-skill-equipment-binding-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-skill-equipment-binding-test PRIVATE ep45-live-world)
foreach(equipment_case IN ITEMS equipment equipment_remove user_skill_runtime_equipment)
    add_executable(ep45-reference-${equipment_case}-test "${REFERENCE}/tests/${equipment_case}_unit.cpp")
    target_include_directories(ep45-reference-${equipment_case}-test PRIVATE "${REFERENCE}/tests")
    target_link_libraries(ep45-reference-${equipment_case}-test PRIVATE eternity_game)
endforeach()

add_executable(ep45-reference-user_skill_runtime_learn-test "${REFERENCE}/tests/user_skill_runtime_learn_unit.cpp")
target_include_directories(ep45-reference-user_skill_runtime_learn-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-user_skill_runtime_learn-test PRIVATE eternity_game)

add_executable(ep45-reference-user_skill_runtime_persist-test "${REFERENCE}/tests/user_skill_runtime_persist_unit.cpp")
target_include_directories(ep45-reference-user_skill_runtime_persist-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-user_skill_runtime_persist-test PRIVATE eternity_game)

add_executable(ep45-reference-user_skill_runtime_use-test "${REFERENCE}/tests/user_skill_runtime_use_unit.cpp")
target_include_directories(ep45-reference-user_skill_runtime_use-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-user_skill_runtime_use-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_weapon_wear-test "${REFERENCE}/tests/vertical_combat_weapon_wear_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_weapon_wear-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_weapon_wear-test PRIVATE eternity_game)

add_executable(ep45-bag-move-replica-test bag_move_replica_test.cpp)
target_link_libraries(ep45-bag-move-replica-test PRIVATE ep45-live-world)

add_executable(ep45-reference-user_skill_runtime_cost-test "${REFERENCE}/tests/user_skill_runtime_cost_unit.cpp")
target_include_directories(ep45-reference-user_skill_runtime_cost-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-user_skill_runtime_cost-test PRIVATE eternity_game)

add_executable(ep45-reference-user_skill_runtime_ready-test "${REFERENCE}/tests/user_skill_runtime_ready_unit.cpp")
target_include_directories(ep45-reference-user_skill_runtime_ready-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-user_skill_runtime_ready-test PRIVATE eternity_game)

add_executable(ep45-reference-user_skill_runtime_attack-test "${REFERENCE}/tests/user_skill_runtime_attack_unit.cpp")
target_include_directories(ep45-reference-user_skill_runtime_attack-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-user_skill_runtime_attack-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_range-test "${REFERENCE}/tests/vertical_combat_range_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_range-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_range-test PRIVATE eternity_game)

add_executable(ep45-drop-replica-guard-test drop_replica_guard_test.cpp)
target_link_libraries(ep45-drop-replica-guard-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_skill_success-test "${REFERENCE}/tests/vertical_combat_skill_success_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_skill_success-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_skill_success-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_skill_damage-test "${REFERENCE}/tests/vertical_combat_skill_damage_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_skill_damage-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_skill_damage-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_skill_hit_prefix-test "${REFERENCE}/tests/vertical_combat_skill_hit_prefix_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_skill_hit_prefix-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_skill_hit_prefix-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_skill_primary-test "${REFERENCE}/tests/vertical_combat_skill_primary_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_skill_primary-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_skill_primary-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_skill_tail-test "${REFERENCE}/tests/vertical_combat_skill_tail_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_skill_tail-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_skill_tail-test PRIVATE eternity_game)

add_executable(ep45-reference-vertical_combat_item_option-test "${REFERENCE}/tests/vertical_combat_item_option_unit.cpp")
target_include_directories(ep45-reference-vertical_combat_item_option-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-vertical_combat_item_option-test PRIVATE eternity_game)

add_executable(ep45-reference-user_skill_runtime_strike-test "${REFERENCE}/tests/user_skill_runtime_strike_unit.cpp")
target_include_directories(ep45-reference-user_skill_runtime_strike-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-user_skill_runtime_strike-test PRIVATE eternity_game)

add_executable(ep45-reference-effect_timers-test "${REFERENCE}/tests/effect_timers_unit.cpp")
target_include_directories(ep45-reference-effect_timers-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-effect_timers-test PRIVATE eternity_game)

add_executable(ep45-reference-effect_cycle-test "${REFERENCE}/tests/effect_cycle_unit.cpp")
target_include_directories(ep45-reference-effect_cycle-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-effect_cycle-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_applied_skills_application-test "${REFERENCE}/tests/mob_applied_skills_application_unit.cpp")
target_include_directories(ep45-reference-mob_applied_skills_application-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_applied_skills_application-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_applied_skills_expiration-test "${REFERENCE}/tests/mob_applied_skills_expiration_unit.cpp")
target_include_directories(ep45-reference-mob_applied_skills_expiration-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_applied_skills_expiration-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_applied_skills_time_damage-test "${REFERENCE}/tests/mob_applied_skills_time_damage_unit.cpp")
target_include_directories(ep45-reference-mob_applied_skills_time_damage-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_applied_skills_time_damage-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_applied_skills_catalog_lifecycle-test "${REFERENCE}/tests/mob_applied_skills_catalog_lifecycle_unit.cpp")
target_include_directories(ep45-reference-mob_applied_skills_catalog_lifecycle-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_applied_skills_catalog_lifecycle-test PRIVATE eternity_game)

# Pinned original mob idle, combat, actor and death regression fixtures.
foreach(mob_case IN ITEMS vertical_mobs vertical_mobs_actor vertical_mobs_cursor mob_ai_states_combat mob_targeting_lifecycle_death)
    add_executable(ep45-reference-${mob_case}-test "${REFERENCE}/tests/${mob_case}_unit.cpp")
    target_include_directories(ep45-reference-${mob_case}-test PRIVATE "${REFERENCE}/tests")
    target_link_libraries(ep45-reference-${mob_case}-test PRIVATE eternity_game)
endforeach()

add_executable(ep45-reference-mob_targeting_find-test "${REFERENCE}/tests/mob_targeting_find_unit.cpp")
target_include_directories(ep45-reference-mob_targeting_find-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_targeting_find-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_ai_states_idle-test "${REFERENCE}/tests/mob_ai_states_idle_unit.cpp")
target_include_directories(ep45-reference-mob_ai_states_idle-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_ai_states_idle-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_ai_states_return-test "${REFERENCE}/tests/mob_ai_states_return_unit.cpp")
target_include_directories(ep45-reference-mob_ai_states_return-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_ai_states_return-test PRIVATE eternity_game)

# Original ordinary death, rebirth, and the canonical damage ledger.
foreach(lifecycle_case IN ITEMS damage mob_targeting_lifecycle mob_targeting_lifecycle_ordinary mob_drops_actor_rebirth)
    add_executable(ep45-reference-${lifecycle_case}-test "${REFERENCE}/tests/${lifecycle_case}_unit.cpp")
    target_include_directories(ep45-reference-${lifecycle_case}-test PRIVATE "${REFERENCE}/tests")
    target_link_libraries(ep45-reference-${lifecycle_case}-test PRIVATE eternity_game)
endforeach()

add_executable(ep45-world-resource-check world_resource_check_main.cpp)
target_link_libraries(ep45-world-resource-check PRIVATE ep45-live-world ep45-map-bootstrap)
# Resource loader also references the existing map preflight in whole-archive.
target_link_libraries(ep45-live-world PUBLIC ep45-map-bootstrap)

add_executable(ep45-reference-mob_drops_actor_rebirth_bridge-test "${REFERENCE}/tests/mob_drops_actor_rebirth_bridge_unit.cpp")
target_include_directories(ep45-reference-mob_drops_actor_rebirth_bridge-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_drops_actor_rebirth_bridge-test PRIVATE eternity_game)

add_executable(ep45-reference-mob_drops_actor_death_metadata-test "${REFERENCE}/tests/mob_drops_actor_death_metadata_unit.cpp")
target_include_directories(ep45-reference-mob_drops_actor_death_metadata-test PRIVATE "${REFERENCE}/tests")
target_link_libraries(ep45-reference-mob_drops_actor_death_metadata-test PRIVATE eternity_game)
