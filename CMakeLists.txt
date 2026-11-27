cmake_minimum_required(VERSION 3.25)
project(VCOnlineServer VERSION 0.1.0 LANGUAGES CXX)
include(CTest)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(nlohmann_json 3.11 REQUIRED)
add_library(vco_core
  src/game/bbo_quest_catalogue.cpp src/game/bbo_profession_quests.cpp src/game/bbo_character_level.cpp
  src/protocol/client_profile.cpp
  src/game/native_ini.cpp
  src/game/path_grid_query.cpp
  src/game/quest_tracking.cpp
  src/game/client_control.cpp
  src/game/bbo_tutorial.cpp
  src/diagnostics/protocol_gaps.cpp src/game/client_diagnostics.cpp
  src/protocol/password.cpp src/security/password_verifier.cpp src/security/login_verifier.cpp
  src/storage/credentials.cpp
  src/game/command_permissions.cpp src/game/character_appearance.cpp
  src/protocol/codec.cpp src/protocol/packets.cpp src/protocol/identity.cpp src/protocol/table_snapshot.cpp
  src/runtime/rpc.cpp src/runtime/rejected_call.cpp src/storage/repository.cpp src/game/data.cpp src/game/clock.cpp src/game/player.cpp
  src/runtime/zone_routes.cpp src/runtime/interest_index.cpp
  src/game/player_transfer.cpp src/game/account_remote.cpp
  src/game/scene_arrival.cpp src/runtime/entity_ids.cpp
  src/game/motion.cpp src/game/stats.cpp src/game/scene.cpp src/game/state_projection.cpp
  src/game/inventory_projection.cpp src/game/ocean_map.cpp src/game/commands.cpp
  src/game/shortcuts.cpp
  src/game/resource_events.cpp
  src/game/quest_rules.cpp
  src/game/native_dialogue_resources.cpp
  src/game/search_areas.cpp
  src/game/native_movement.cpp
  src/game/shop_pricing.cpp
  src/game/voyage.cpp src/game/ship_progression.cpp
  src/game/ship_projection.cpp
  src/game/combat_rules.cpp src/game/land_world.cpp src/game/monster_movement.cpp src/game/land_combat.cpp
  src/game/player_visibility.cpp
  src/game/actor_states.cpp src/game/combat_interaction.cpp src/game/equipment_wear.cpp
  src/game/commands_actions.cpp src/game/sea_strategy.cpp
  src/game/unique_skills.cpp src/game/stunt_effects.cpp
  src/game/sea_world.cpp src/game/sea_rules.cpp src/game/naval_combat.cpp
  src/game/sea_damage.cpp src/game/ship_recovery.cpp src/protocol/sea_packets.cpp
  src/game/ship_services.cpp src/game/shipyard_menu.cpp src/protocol/ui_text.cpp
  src/game/debug_commands.cpp
  src/game/equipment_repair.cpp
  src/storage/account_commit.cpp src/storage/atomic_commit.cpp
  src/storage/lease_handoff.cpp
  src/storage/login_migration.cpp
  src/game/tutorial.cpp src/game/tutorial_text.cpp src/game/voyage_provisions.cpp
  src/game/actor_transactions.cpp
  src/game/actor_host.cpp src/game/actor_host_requests.cpp
  src/game/player_directory.cpp src/game/trade_session.cpp src/game/trade_offers.cpp src/game/trade_transfer.cpp
  src/game/directed_items.cpp
  src/game/warehouse_store.cpp src/game/warehouse.cpp
  src/game/skill_target.cpp src/game/pet_projection.cpp src/game/pet_actions.cpp
  src/game/stall_listings.cpp src/game/stall_session.cpp src/game/stall_exchange.cpp src/game/stall_repair.cpp
  src/game/nobility.cpp
  src/game/account_directory.cpp src/game/account_leases.cpp
  src/game/mail_projection.cpp src/game/mail_delivery.cpp
  src/game/mail_send.cpp
  src/game/mail_commands.cpp src/game/mail_parcels.cpp src/game/inventory_load.cpp
  src/protocol/social_packets.cpp
  src/protocol/guild_packets.cpp
  src/social/session_handoffs.cpp
  src/social/presence.cpp src/social/chat.cpp src/social/team_invitations.cpp src/social/team_members.cpp
  src/social/guild_engine.cpp src/social/guild_membership.cpp src/social/guild_administration.cpp
  src/social/guild_departments.cpp src/social/guild_diplomacy.cpp src/social/guild_commands.cpp
  src/social/guild_projection.cpp
  src/social/guild_context.cpp src/social/guild_service.cpp src/social/guild_plans.cpp src/social/guild_options.cpp
  src/game/social_profile.cpp src/game/friends.cpp
  src/game/guild_commands.cpp src/game/guild_commit.cpp
  src/game/money_transfer.cpp src/game/bank.cpp
  src/game/fleet_market.cpp src/game/fleet_menu.cpp src/game/fleet_rebuild.cpp src/game/fleet_dye.cpp
  src/game/surface.cpp src/game/path_grid.cpp src/game/navigation.cpp src/game/movement.cpp
  src/game/items.cpp src/game/localization.cpp src/game/inventory.cpp src/game/dialogue.cpp
  src/game/shops.cpp src/game/shop_buyback.cpp src/game/progression.cpp src/game/prologue.cpp src/game/fleet.cpp src/game/shipyard.cpp
  src/game/item_delivery.cpp src/game/quests.cpp src/game/resource_stock.cpp src/game/resources.cpp src/game/crafting.cpp src/game/skill_tutor.cpp src/game/travel.cpp)
target_include_directories(vco_core PUBLIC include)
target_compile_features(vco_core PUBLIC cxx_std_20)
target_compile_definitions(vco_core PUBLIC ASIO_STANDALONE)
target_link_libraries(vco_core PUBLIC Threads::Threads OpenSSL::Crypto SQLite::SQLite3 nlohmann_json::nlohmann_json)
set(VCO_ZONE_SOURCES src/services/zone.cpp src/services/zone/actor_lifecycle.cpp
  src/services/zone/requests.cpp src/services/zone/tick.cpp src/services/zone/join.cpp
  src/services/zone/bindings.cpp src/services/zone/transfers.cpp src/services/zone/accounts.cpp)
set(VCO_GATEWAY_SOURCES src/services/gateway.cpp src/services/gateway/connection.cpp src/services/gateway/routing.cpp)
add_executable(vco-service src/app/main.cpp ${VCO_GATEWAY_SOURCES} src/services/auth.cpp
  src/services/storage.cpp src/services/social_service.cpp ${VCO_ZONE_SOURCES})
target_link_libraries(vco-service PRIVATE vco_core)
add_executable(vco-account src/app/account.cpp)
add_executable(vco-content src/app/content.cpp)
target_link_libraries(vco-content PRIVATE vco_core)
target_link_libraries(vco-account PRIVATE vco_core)
foreach(target vco_core vco-service vco-account vco-content)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
endforeach()
if(BUILD_TESTING)
  add_executable(vco-fixture-identity tests/fixture_identity.cpp)
  target_link_libraries(vco-fixture-identity PRIVATE vco_core)
  add_executable(vco-tests tests/core_tests.cpp tests/protocol_parity.cpp tests/navigation_tests.cpp tests/gameplay_tests.cpp tests/progress_tests.cpp tests/travel_tests.cpp tests/voyage_tests.cpp tests/combat_tests.cpp tests/interaction_tests.cpp tests/naval_tests.cpp tests/rpc_tests.cpp tests/fleet_tests.cpp)
  target_sources(vco-tests PRIVATE tests/client_profile_tests.cpp)
  target_sources(vco-tests PRIVATE tests/bbo_tutorial_tests.cpp)
  target_sources(vco-tests PRIVATE tests/bbo_navigation_tests.cpp)
  target_sources(vco-tests PRIVATE tests/quest_tracking_tests.cpp)
  target_sources(vco-tests PRIVATE tests/bbo_profession_quests_tests.cpp)
  target_sources(vco-tests PRIVATE tests/native_ini_tests.cpp)
  target_sources(vco-tests PRIVATE tests/repair_tests.cpp)
  target_sources(vco-tests PRIVATE tests/tutorial_tests.cpp)
  target_sources(vco-tests PRIVATE tests/storage_tests.cpp)
  target_sources(vco-tests PRIVATE tests/storage_service_tests.cpp src/services/storage.cpp)
  target_sources(vco-tests PRIVATE tests/actor_transaction_tests.cpp)
  target_sources(vco-tests PRIVATE tests/trade_tests.cpp)
  target_sources(vco-tests PRIVATE tests/inventory_services_tests.cpp)
  target_sources(vco-tests PRIVATE tests/pet_tests.cpp)
  target_sources(vco-tests PRIVATE tests/stall_tests.cpp)
  target_sources(vco-tests PRIVATE tests/ocean_map_tests.cpp)
  target_sources(vco-tests PRIVATE tests/economy_tests.cpp)
  target_sources(vco-tests PRIVATE tests/account_directory_tests.cpp)
  target_sources(vco-tests PRIVATE tests/mail_tests.cpp)
  target_sources(vco-tests PRIVATE tests/social_tests.cpp)
  target_sources(vco-tests PRIVATE tests/social_service_tests.cpp src/services/social_service.cpp)
  target_sources(vco-tests PRIVATE tests/money_transfer_tests.cpp)
  target_sources(vco-tests PRIVATE tests/lease_handoff_tests.cpp)
  target_sources(vco-tests PRIVATE tests/actor_host_tests.cpp)
  target_sources(vco-tests PRIVATE tests/guild_tests.cpp)
  target_sources(vco-tests PRIVATE tests/guild_service_tests.cpp)
  target_sources(vco-tests PRIVATE tests/login_identity_tests.cpp tests/login_migration_tests.cpp)
  target_sources(vco-tests PRIVATE tests/auth_service_tests.cpp src/services/auth.cpp)
  target_sources(vco-tests PRIVATE tests/shortcut_tests.cpp)
  target_sources(vco-tests PRIVATE tests/scene_metadata_tests.cpp)
  target_sources(vco-tests PRIVATE tests/mining_tests.cpp)
  target_sources(vco-tests PRIVATE tests/quest_journal_tests.cpp)
  target_sources(vco-tests PRIVATE tests/starter_regression_tests.cpp)
  target_sources(vco-tests PRIVATE tests/resource_object_tests.cpp)
  target_sources(vco-tests PRIVATE tests/naval_outcome_tests.cpp tests/hide_delivery_tests.cpp)
  target_sources(vco-tests PRIVATE tests/quest_marker_tests.cpp)
  target_sources(vco-tests PRIVATE tests/quest_handin_tests.cpp tests/quest_validation_tests.cpp tests/animation_tests.cpp)
  target_sources(vco-tests PRIVATE tests/skill_tutor_tests.cpp tests/native_dialogue_tests.cpp)
  target_sources(vco-tests PRIVATE tests/character_appearance_tests.cpp)
  target_sources(vco-tests PRIVATE tests/creation_metadata_tests.cpp)
  target_sources(vco-tests PRIVATE tests/npc_service_tests.cpp)
  target_sources(vco-tests PRIVATE tests/bank_tests.cpp)
  target_sources(vco-tests PRIVATE tests/protocol_diagnostics_tests.cpp)
  target_sources(vco-tests PRIVATE tests/naval_tutorial_tests.cpp)
  target_sources(vco-tests PRIVATE tests/walk_mesh_tests.cpp)
  target_sources(vco-tests PRIVATE tests/movement_tests.cpp tests/monster_movement_tests.cpp)
  target_sources(vco-tests PRIVATE tests/forging_tests.cpp tests/resource_cycle_tests.cpp)
  target_sources(vco-tests PRIVATE tests/land_interaction_tests.cpp)
  target_sources(vco-tests PRIVATE tests/prologue_tests.cpp)
  target_sources(vco-tests PRIVATE tests/naval_checkpoint_tests.cpp)
  target_sources(vco-tests PRIVATE tests/travel_gate_tests.cpp tests/sea_travel_tests.cpp)
  target_sources(vco-tests PRIVATE tests/equipment_regression_tests.cpp)
  target_sources(vco-tests PRIVATE tests/transfer_failure_tests.cpp)
  target_sources(vco-tests PRIVATE tests/session_handoff_tests.cpp)
  target_sources(vco-tests PRIVATE tests/social_handoff_tests.cpp)
  target_sources(vco-tests PRIVATE tests/zone_owner_tests.cpp ${VCO_ZONE_SOURCES})
  target_sources(vco-tests PRIVATE tests/zone_routes_tests.cpp)
  target_sources(vco-tests PRIVATE tests/player_transfer_tests.cpp)
  target_sources(vco-tests PRIVATE tests/entity_ids_tests.cpp)
  target_sources(vco-tests PRIVATE tests/zone_transfer_tests.cpp)
  target_sources(vco-tests PRIVATE tests/gateway_routing_tests.cpp ${VCO_GATEWAY_SOURCES} src/services/auth.cpp)
  target_sources(vco-tests PRIVATE tests/cross_zone_accounts_tests.cpp)
  target_sources(vco-tests PRIVATE tests/interest_index_tests.cpp)
  target_sources(vco-tests PRIVATE tests/tick_metrics_tests.cpp)
  target_sources(vco-tests PRIVATE tests/storage_rejection_tests.cpp)
  target_sources(vco-tests PRIVATE tests/write_batch_tests.cpp)
  target_link_libraries(vco-tests PRIVATE vco_core)
  target_sources(vco-tests PRIVATE tests/command_permissions_tests.cpp)
  target_sources(vco-tests PRIVATE tests/command_permissions_wire_tests.cpp)
  target_sources(vco-tests PRIVATE tests/password_tests.cpp tests/password_auth_tests.cpp)
  target_sources(vco-tests PRIVATE tests/login_verifier_queue_tests.cpp)
  add_test(NAME core COMMAND vco-tests)
  set_tests_properties(core PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
