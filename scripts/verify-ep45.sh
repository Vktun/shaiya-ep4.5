#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
cd "$ROOT"
JOBS="${EP45_BUILD_JOBS:-2}"
if [[ ! "$JOBS" =~ ^[1-9][0-9]*$ ]]; then
    echo 'EP45_BUILD_JOBS must be a positive integer.' >&2
    exit 2
fi
case "${1:-independent}" in
    independent)
        [[ $# -le 1 ]] || exit 2
        cmake -S . -B build/independent -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
        cmake --build build/independent --parallel "$JOBS"
        ctest --test-dir build/independent --output-on-failure --no-tests=error
        python3 tests/test_capture_equipment_evidence.py
        ;;
    --authorized-reference)
        [[ $# -eq 1 ]] || exit 2
        # Explicit flag is an operator assertion of permission. No flag is
        # inferred from a previous independent build or an environment value.
        cmake -S src/server/login_compat -B build/login-compat -G Ninja -DEP45_AUTHORIZED_REFERENCE=ON
        cmake --build build/login-compat --target ep45-login-probe ep45-map-check ep45-character-check ep45-world-link-check ep45-zone-objects-test ep45-mob-runtime-test ep45-zone-entry-view-test ep45-login-tcp-smoke ep45-world-handoff-smoke ep45-creation-check ep45-character-restore-check-test ep45-actor-effect-restore-test ep45-instance-wait-test ep45-reference-combat-scheduler-test ep45-reference-vertical_combat_hit-test ep45-reference-vertical_combat_live_damage-test ep45-reference-vertical_combat_retarget-test ep45-reference-mob_death-test ep45-reference-experience_award-test ep45-reference-mob_quests-test ep45-reference-vertical_quests-test ep45-reference-mob_drops_range_delivery-test ep45-reference-mob_drops_delivery_bridge-test ep45-reference-zone_mob_deaths-test ep45-reference-mob_drops_catalog-test ep45-reference-mob_drops_sequence-test ep45-reference-inventory-test ep45-reference-item_pick-test ep45-reference-vertical_inventory-test ep45-reference-item_ids-test ep45-reference-inventory_save-test ep45-reference-inventory_replica_flow-test ep45-reference-vertical_world_inventory_session-test ep45-reference-vertical_world_inventory_quest-test ep45-skill-equipment-binding-test ep45-reference-equipment-test ep45-reference-equipment_remove-test ep45-reference-user_skill_runtime_equipment-test ep45-reference-user_skill_runtime_learn-test ep45-reference-user_skill_runtime_persist-test ep45-reference-user_skill_runtime_use-test ep45-reference-vertical_combat_weapon_wear-test ep45-bag-move-replica-test ep45-reference-user_skill_runtime_cost-test ep45-reference-user_skill_runtime_ready-test ep45-reference-user_skill_runtime_attack-test ep45-reference-vertical_combat_range-test ep45-drop-replica-guard-test ep45-reference-vertical_combat_skill_success-test ep45-reference-vertical_combat_skill_damage-test ep45-reference-vertical_combat_skill_hit_prefix-test ep45-reference-vertical_combat_skill_primary-test ep45-reference-vertical_combat_skill_tail-test ep45-reference-vertical_combat_item_option-test ep45-reference-user_skill_runtime_strike-test ep45-reference-effect_timers-test ep45-reference-effect_cycle-test ep45-reference-mob_applied_skills_application-test ep45-reference-mob_applied_skills_expiration-test ep45-reference-mob_applied_skills_time_damage-test ep45-reference-mob_applied_skills_catalog_lifecycle-test ep45-reference-vertical_mobs-test ep45-reference-vertical_mobs_actor-test ep45-reference-vertical_mobs_cursor-test ep45-reference-mob_ai_states_combat-test ep45-reference-mob_targeting_lifecycle_death-test ep45-reference-mob_targeting_find-test ep45-reference-mob_ai_states_idle-test ep45-reference-mob_ai_states_return-test ep45-reference-damage-test ep45-reference-mob_targeting_lifecycle-test ep45-reference-mob_targeting_lifecycle_ordinary-test ep45-reference-mob_drops_actor_rebirth-test ep45-world-resource-check ep45-reference-mob_drops_actor_rebirth_bridge-test ep45-reference-mob_drops_actor_death_metadata-test --parallel "$JOBS"
        rc=0
        build/login-compat/ep45-login-probe --isolated-roster missing.sqlite || rc=$?
        test "$rc" -eq 2
        rc=0
        build/login-compat/ep45-world-resource-check || rc=$?
        test "$rc" -eq 2
        python3 tests/test_map_check.py build/login-compat/ep45-map-check -v
        python3 tests/test_character_check_cli.py build/login-compat/ep45-character-check -v
        python3 tests/test_creation_check_cli.py build/login-compat/ep45-creation-check -v
        timeout 45s build/login-compat/ep45-reference-vertical_combat_hit-test
        timeout 45s build/login-compat/ep45-reference-vertical_combat_live_damage-test references/core/Eternity/tests/data/mob-combat-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_retarget-test references/core/Eternity/tests/data/vertical_combat_retarget_oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_death-test references/core/Eternity/tests/data/mob-death-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-experience_award-test references/core/Eternity/tests/data/experience-award-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_quests-test references/core/Eternity/tests/data/mob-quest-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_quests-test
        timeout 45s build/login-compat/ep45-reference-mob_drops_range_delivery-test references/core/Eternity/tests/data/mob-drops-range-delivery-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_drops_delivery_bridge-test references/core/Eternity/tests/data/mob-drops-bridge-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-zone_mob_deaths-test
        timeout 45s build/login-compat/ep45-reference-mob_drops_catalog-test references/core/Eternity/tests/data/mob-drops-catalog-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_drops_sequence-test references/core/Eternity/tests/data/mob-drops-sequence-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-inventory-test references/core/Eternity/tests/data/inventory-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-item_pick-test references/core/Eternity/tests/data/item-pick-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_inventory-test \
            references/core/Eternity/tests/data/vertical-inventory-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-drop-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-exchange-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-offer-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-response-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-invite-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-control-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-capacity-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-preflight-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-ready-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-expiry-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-money-log-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-money-phase-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-transfer-packets-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-transfer-db-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-item-log-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-item-phase-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-item-selection-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-split-failure-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-split-ownership-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-split-flow-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-db-bag-boundary-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-exchange-ipv4-oracle.tsv \
            references/core/Eternity/tests/data/vertical-inventory-whole-flow-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-item_ids-test
        timeout 45s build/login-compat/ep45-reference-inventory_save-test references/core/Eternity/tests/data/inventory-save-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-inventory_replica_flow-test
        timeout 45s build/login-compat/ep45-reference-vertical_world_inventory_session-test
        timeout 45s build/login-compat/ep45-reference-vertical_world_inventory_quest-test
        timeout 45s build/login-compat/ep45-skill-equipment-binding-test
        timeout 45s build/login-compat/ep45-reference-equipment-test references/core/Eternity/tests/data/equipment-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-equipment_remove-test references/core/Eternity/tests/data/equipment-remove-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-equipment_remove-test references/core/Eternity/tests/data/equipment-remove-actor-oracle.tsv actor
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_equipment-test references/core/Eternity/tests/data/user-skill-runtime-equipment-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_learn-test references/core/Eternity/tests/data/user-skill-runtime-learn-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_persist-test references/core/Eternity/tests/data/user-skill-runtime-persist-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_use-test references/core/Eternity/tests/data/user-skill-runtime-use-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_weapon_wear-test references/core/Eternity/tests/data/vertical_combat_weapon_wear_oracle.tsv
        timeout 45s build/login-compat/ep45-bag-move-replica-test
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_cost-test references/core/Eternity/tests/data/user-skill-runtime-cost-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_ready-test references/core/Eternity/tests/data/user-skill-runtime-ready-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_attack-test references/core/Eternity/tests/data/user-skill-runtime-attack-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_range-test references/core/Eternity/tests/data/vertical_combat_range_oracle.tsv
        timeout 45s build/login-compat/ep45-drop-replica-guard-test
        timeout 45s build/login-compat/ep45-reference-vertical_combat_skill_success-test references/core/Eternity/tests/data/vertical_combat_skill_success_oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_skill_damage-test references/core/Eternity/tests/data/vertical_combat_skill_damage_oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_skill_hit_prefix-test references/core/Eternity/tests/data/vertical_combat_skill_hit_prefix_oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_skill_primary-test references/core/Eternity/tests/data/vertical_combat_skill_primary_oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_skill_tail-test references/core/Eternity/tests/data/vertical_combat_skill_tail_oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_combat_item_option-test references/core/Eternity/tests/data/vertical_combat_item_option_oracle.tsv
        timeout 45s build/login-compat/ep45-reference-user_skill_runtime_strike-test references/core/Eternity/tests/data/user-skill-runtime-strike-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-effect_timers-test references/core/Eternity/tests/data/effect-timer-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-effect_cycle-test references/core/Eternity/tests/data/effect-cycle-oracle.tsv references/core/Eternity/tests/data/effect-load-filter-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_applied_skills_application-test references/core/Eternity/tests/data/mob-applied-skills-application-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_applied_skills_expiration-test references/core/Eternity/tests/data/mob-applied-skills-expiration-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_applied_skills_time_damage-test references/core/Eternity/tests/data/mob-applied-skills-time-damage-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_applied_skills_catalog_lifecycle-test
        timeout 45s build/login-compat/ep45-reference-vertical_mobs-test references/core/Eternity/tests/data/vertical-mobs-ordinary-oracle.tsv references/core/Eternity/tests/data/vertical-mobs-movement-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-vertical_mobs_actor-test
        timeout 45s build/login-compat/ep45-reference-vertical_mobs_cursor-test references/core/Eternity/tests/data/vertical_mobs_cursor-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_ai_states_combat-test references/core/Eternity/tests/data/mob_ai_states_combat-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_targeting_lifecycle_death-test references/core/Eternity/tests/data/mob-targeting-lifecycle-death-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_targeting_find-test references/core/Eternity/tests/data/mob-targeting-find-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_ai_states_idle-test references/core/Eternity/tests/data/mob_ai_states_idle-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_ai_states_return-test references/core/Eternity/tests/data/mob_ai_states_return-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-damage-test references/core/Eternity/tests/data/damage-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_targeting_lifecycle-test references/core/Eternity/tests/data/mob-targeting-lifecycle-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_targeting_lifecycle_ordinary-test references/core/Eternity/tests/data/mob-targeting-lifecycle-ordinary-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_drops_actor_rebirth-test references/core/Eternity/tests/data/mob-drops-actor-rebirth-oracle.tsv
        timeout 45s build/login-compat/ep45-reference-mob_drops_actor_rebirth_bridge-test
        timeout 45s build/login-compat/ep45-reference-mob_drops_actor_death_metadata-test references/core/Eternity/tests/data/mob-drops-actor-death-metadata.tsv
        for test in ep45-reference-combat-scheduler-test ep45-instance-wait-test ep45-actor-effect-restore-test ep45-character-restore-check-test ep45-login-tcp-smoke ep45-world-handoff-smoke ep45-world-link-check ep45-zone-objects-test ep45-mob-runtime-test ep45-zone-entry-view-test; do
            timeout 45s "build/login-compat/$test"
        done
        ;;
    *)
        echo 'Usage: bash scripts/verify-ep45.sh [independent|--authorized-reference]' >&2
        exit 2
        ;;
esac
