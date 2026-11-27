#pragma once
#include "vco/game/actor_transactions.hpp"
#include "vco/game/fleet_views.hpp"
#include "vco/game/inventory_cursor.hpp"
#include "vco/game/motion.hpp"
#include "vco/game/navigation.hpp"
#include "vco/game/shop_buyback.hpp"
#include "vco/game/stall.hpp"
#include "vco/game/trade.hpp"
#include "vco/game/tutorial_progress.hpp"
#include "vco/protocol/table_snapshot.hpp"
#include "vco/protocol/view_snapshot.hpp"
#include <chrono>
#include <deque>
#include <functional>
#include <set>
namespace vco::game {
struct Monster;
struct SeaShip;
struct VolleyDamage;
// A zone owns each actor and all its components; storage never mutates these objects.
struct Player : AccountActor {
    Data &data;
    // Borrowed only during handle(); diagnostics copy their bounded sample before returning.
    const Bytes *diagnostic_input = nullptr;
    int slot = 0, object = 0, scene = 0, talking = 0;
    std::optional<int> active_character() const override {
        return slot;
    }
    Json properties = Json::object();
    Motion motion;
    float height = 0;
    bool sea = false;
    bool force_land = false;
    std::function<bool(ActorOperation)> transact;
    std::function<void(std::vector<std::string>, CharactersResolved)> resolve_characters;
    std::function<void(std::vector<std::string>)> social_action;
    std::function<void(Json)> guild_action;
    std::function<bool(int, Vec3)> transfer_scene;
    bool guild_founding = false;
    Json guild_context() const;
    bool guild_command(const std::vector<std::string> &words);
    void guild_option(int npc, int option);
    void apply_social(const Json &event);
    Json social_profile() const;
    bool social_command(const std::vector<std::string> &words);
    void change_friend(std::string name, bool add, bool blacklist);
    protocol::TableSnapshot letter_table{"ShortMessage"}, parcel_table{"RecvItem"};
    protocol::ViewSnapshot parcel_view{29, 3};
    bool mail_command(const std::vector<std::string> &words);
    void mail_state();
    void announce_letters();
    void receive_mail();
    void send_parcels();
    void keep_letter(int id);
    void discard_letter(int id);
    void send_letter(int view, int slot, const std::string &recipients, std::string content);
    void send_parcel(int view, int slot, int amount, const std::string &recipient, std::string message);
    void take_parcel(int slot, int destination);
    Trade trade;
    Stall stall;
    bool stall_command(const std::vector<std::string> &words);
    bool stall_refused();
    void ensure_stall_view();
    Json stall_properties(const StallEntry &entry, int slot) const;
    bool valid_stall_entry(const StallEntry &entry);
    void stall_sell(int view, int slot, int amount, int price);
    void check_stall_buy(int slot, const std::string &typed);
    void stall_buy(int slot, int amount, int price);
    void remove_stall_entry(int slot);
    void start_stall(int repair_price, std::string info);
    void stop_stall();
    void open_booth(const std::shared_ptr<Player> &owner);
    void close_booth();
    std::shared_ptr<Player> booth_owner();
    void stall_progress(int slot);
    void buy_from_stall(int slot, int amount);
    void sell_to_stall(int view, int slot, int amount);
    void exchange_stall_item(const std::shared_ptr<Player> &owner, int listing, int bag_slot, int amount,
                             bool buying);
    void repair_at_stall(int view, int slot);
    void show_nobility(int npc);
    void apply_nobility();
    void grant_title(const std::string &title);
    int selected_player = 0, exchange_target = 0;
    InventoryCursor cursor;
    bool warehouse_open = false;
    protocol::ViewSnapshot warehouse_view{26, 18};
    void open_warehouse(int npc);
    void close_warehouse();
    void warehouse_projection();
    void warehouse_load();
    void warehouse_take(int slot, int amount);
    void warehouse_deposit(int view, int slot, int amount);
    bool warehouse_select(int view, int how, int slot);
    void expand_warehouse();
    int pet_object() const;
    Json pet_properties(const Json &pet) const;
    void pet_menu(int npc);
    void toggle_pet();
    void show_pet();
    void open_pet_window();
    bool click_pet(int target);
    void rename_pet(const std::string &name);
    void command_pet(const std::string &order);
    void gain_pet_experience(int amount);
    const Json *skill_target();
    void set_hand(Json item = nullptr, int view = 3, int slot = 0);
    bool pick_to_hand(int view, int slot, int amount = 2147483647);
    void place_held(const std::string &destination);
    bool directed_item_command(const std::vector<std::string> &words);
    bool trading() const {
        return !trade.partner.expired();
    }
    bool trade_command(const std::vector<std::string> &words);
    bool trade_select(int view, int slot);
    void request_trade(const std::shared_ptr<Player> &target);
    void begin_trade(const std::shared_ptr<Player> &partner);
    void end_trade();
    void cancel_trade(const std::string &reason = {});
    void offer_trade_item(int view, int slot, int amount);
    void withdraw_trade_item(int slot);
    void offer_trade_money(int amount);
    void ready_trade(bool ready);
    void confirm_trade();
    void trade_state();
    void reset_trade_confirmation();
    std::string trade_problem(Player &receiver);
    bool prepare_trade(Player &partner);
    bool within_trade_range(const Player &other) const;
    std::deque<Bytes> commands;
    std::deque<Point> route;
    int pending_talk = 0;
    int pending_resource = 0;
    int combat_target = 0;
    bool sitting = false, walking = false;
    int sea_stance = 0, sea_target = 0;
    bool sea_sunk = false;
    std::uint64_t recovery_epoch = 0;
    std::array<Clock::time_point, 2> sea_ready{};
    Clock::time_point sea_notice_at{};
    Json cannon() const;
    Json ammunition(int side) const;
    bool sea_click(int target);
    void fire_broadside(SeaShip &ship);
    void take_sea_volley(SeaShip &ship);
    void sea_notice(const std::string &message);
    void ship_hull(int value);
    void ship_sail(int value);
    void sailors(int healthy, int wounded);
    void lose_ship(const std::string &enemy);
    void complete_ship_recovery();
    Clock::time_point stance_until{};
    Clock::time_point next_attack{}, attacked_at{};
    std::map<std::string, Clock::time_point> states;
    std::map<std::string, Clock::time_point> skill_ready;
    void start_state(const std::string &name, int seconds);
    void use_unique_skill(int row, int item_view = 0, int item_index = 0);
    bool perform_stunt(const Json &definition, int level, int item_view, int item_index);
    bool strike_stunt(int level, const std::string &target_state, const std::string &weakens, int count = 1,
                      int percent = 100, bool ignore_defence = false);
    bool rapid_repair(int kind, int item_view, int item_index);
    bool state_active(const std::string &name) const;
    void end_state(const std::string &name);
    bool scene_locked();
    void cancel_interaction();
    void start_attack(int id);
    void tick_combat();
    void attack(const Json &definition, Monster &state);
    bool wound(const Json &definition, Monster &state, int amount, std::uint32_t color);
    void take_monster_hit(const Json &definition, Monster &state);
    void wear_equipment();
    void repair_equipment(int tool_view, int view, int slot);
    void play_action(int action, bool attack = false);
    struct Work {
        std::string kind, key;
        int scene;
        Clock::time_point finish;
    };
    std::optional<Work> work;
    std::set<int> visible_resources;
    void cancel_work();
    void tick_work();
    void query_recipe(const std::string &name);
    void craft(const std::string &name);
    bool craft_possible(const Json &recipe);
    void recipe_needs(const Json &recipe);
    bool recipe_view = false, recipe_shown = false;
    protocol::ViewSnapshot ammunition_view, cannon_view{10, 12}, ship_view{11, 1};
    void search_resources();
    void approach_resource();
    void harvest(const Json &node);
    bool can_harvest(const Json &node);
    void resource_visible(const Json &node, bool visible);
    protocol::TableSnapshot accepted_journal{"Task_Accepted"}, objective_journal{"Task_Record"},
        completed_journal{"Task_Completed"}, tracked_journal{"Task_Attached"};
    Json available_tasks = Json::array();
    void quest_state();
    bool quest_open(int id) const;
    void show_quests(int npc);
    void accept_quest(int npc, int id);
    void talk_quests(int npc);
    void count_kill(int id, const std::string &name);
    bool can_receive(const Json &products, const Json &consumed = Json::array(),
                     const Json &withdrawals = Json::array());
    void receive_products(const Json &products);
    Json product(const std::string &name, int amount) const;
    void claim_loot();
    Json shop = Json::object();
    ShopBuyback shop_buyback;
    int prologue_page = 0, prologue_npc = 0;
    int regeneration_tick = 0;
    int supply_clock = 0, voyage_clock = 0;
    bool supplies_warned = false;
    int heal_pool = 0, sp_pool = 0;
    std::map<int, Clock::time_point> cooling;
    Clock::time_point last_second = Clock::now(), logout_at = Clock::time_point::max();
    std::vector<Bytes> output;
    std::function<void(const std::string &, int)> chat;
    std::function<void(int)> scene_changed;
    Player(Data &game, std::string sid)
        : data(game), ammunition_view(9, std::max<std::size_t>(8, game.sea_data["Ammunition"].size())) {
        session = std::move(sid);
    }
    Json &character() {
        return document["Characters"].at(slot);
    }
    const Json &character() const {
        return document["Characters"].at(slot);
    }
    void send(Bytes packet) override {
        output.push_back(std::move(packet));
    }
    void set(const std::string &key, Json value);
    void checkpoint() override;
    void begin(const Json &transfer = Json::object());
    void enter_scene(int id, std::optional<Vec3> position = {});
    void prepare_scene_departure();
    void clear_scene_interactions();
    void state_tables();
    void scene_state();
    void inventory();
    void sync_inventory(const Json &before);
    bool inventory_command(const std::vector<std::string> &words);
    void send_shortcuts(bool clear = true);
    bool shortcut_command(const std::vector<std::string> &words);
    bool action_command(const std::vector<std::string> &words);
    bool debug_command(const std::vector<std::string> &words);
    void set_sail(float fraction);
    void reissue_ship_move();
    void sea_strategy(int stance, int seconds);
    void clear_sea_strategy(bool reissue = true);
    void use_item(int slot);
    void refresh_stats();
    int unique(const std::string &key) const;
    void gain_skill(const std::string &key, std::int64_t amount);
    void skill_level(const std::string &key, int level);
    void skill_state();
    void open_tutor();
    void tutor_lists();
    void tutor(int kind, const std::string &name);
    Json &active_ship();
    std::string ship_name() const;
    const Json &ship_type();
    int ship_max(const std::string &stat);
    int ship_load();
    int supply_cost() const;
    void refresh_supplies();
    void tick_voyage();
    void gain_ship(const std::string &attribute, std::int64_t amount);
    void ensure_ship();
    Json ship_details();
    Json ship_properties();
    void ship_views();
    int ammunition_index(const std::string &name) const;
    bool select_ammunition(int index, int side = -1);
    float ship_speed();
    int ship_turn();
    float sail = 1.f;
    void tick_second();
    void interact(int target);
    void tick_interaction();
    void talk(int target);
    bool service_range();
    const Json *require_npc_service(const std::string &action);
    void choose_option(int target, int option);
    void close_menu();
    void open_shop(const Json &stock);
    void buy(int view, int index, int amount);
    void sell(int shop_view, int view, int index, int amount);
    void open_shop_buyback();
    void remember_shop_sale(const Json &item, int amount, std::int64_t credit);
    void select_shop_buyback(int index);
    void buy_back(int index, int amount);
    void publish_shop_buyback(std::size_t previous_count);
    int most_buyable(const Json &entry);
    int shop_price(const std::string &name) const;
    int sale_price(const std::string &name);
    void price_inventory();
    bool prologue_talk(int target);
    bool prologue_choose(int target, int option);
    void prologue_show(int target, int page);
    void prologue_state();
    void show_prologue();
    bool show_bbo_tutorial();
    void skip_prologue();
    bool tutorial_ready = false;
    std::optional<Point> tutorial_origin, naval_tutorial_origin;
    float naval_saved_distance = 0;
    void tutorial_scene_loaded();
    void tick_tutorial();
    void reconcile_tutorial();
    void tutorial_changed();
    void tutorial_equipment_changed();
    void tutorial_npc_talked(int npc);
    void tutorial_monster_killed(int npc, const std::string &name);
    void tutorial_quest_changed();
    void show_tutorial();
    void tutorial_dialogue(int npc);
    std::string tutorial_instruction();
    std::string tutorial_report_instruction();
    std::string naval_tutorial_instruction();
    tutorial::Readiness voyage_readiness();
    const Json &training_departure() const;
    int missing_voyage_provisions();
    std::string voyage_provisions_offer();
    void buy_voyage_provisions(int npc);
    void open_yard();
    bool shipyard_service();
    bool pay_shipyard(std::int64_t cost);
    int sailor_cost();
    int ship_repair_cost();
    void shipyard_menu(int target);
    bool shipyard_option(int target, int option);
    bool ship_service_command(const std::vector<std::string> &words);
    void shipyard_say(int target, const std::string &message, int back = 139);
    void ask_ship_repair();
    void repair_ship();
    void ask_sailors(bool dismiss = false);
    void change_sailors(int amount, bool dismiss = false);
    void heal_sailors();
    void rename_ship(const std::string &name);
    void dye_sail(const std::string &cloth);
    void sail_cloths(int target);
    FleetViews fleet_views;
    bool fleet_command(const std::vector<std::string> &words);
    bool fleet_option(int target, int option);
    void fleet_menu(int target);
    void ship_market();
    void buy_ship(int index, bool flagship, std::string name);
    void open_dock();
    void change_ship(int index);
    void switch_ship(int index);
    void close_fleet_views();
    bool may_command(const Json &type);
    std::string command_refusal(const Json &type) const;
    void open_rebuild(int target);
    void query_rebuild(int index);
    void rebuild_ship(int index);
    void rebuild_result(bool close, const std::string &message);
    void open_dye(int target);
    void fleet_dye(bool sail, std::string key);
    void fleet_supplies(int target);
    void buy_fleet_supply(int index);
    void travel(int id, Vec3 position);
    struct TravelArrival {
        int link, scene;
        Point previous;
    };
    std::optional<TravelArrival> arrival;
    int leave_state = -2;
    void show_links();
    bool click_link(int id);
    void watch_link(Point from, Point to);
    void tick_travel();
    void use_link(const Json &link);
    bool ready_to_sail();
    bool coast_exit();
    bool leave_coast();
    void sail_off();
    void refresh_exit(bool force = false);
    bool leave_prologue_battle();
    void start_prologue_battle();
    bool inventory_sent = false;
    void compute_stats();
    void move_to(std::vector<Point> points);
    void next_segment();
    void tick_movement();
    void stop();
    void handle(const Bytes &packet);
    void command(const std::vector<std::string> &words);
    void visit_ocean();
    void show_object(int id, int kind, int model, Json props, Vec3 position);
};
} // namespace vco::game
