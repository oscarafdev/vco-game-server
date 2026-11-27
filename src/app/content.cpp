#include "vco/game/bbo_quest_catalogue.hpp"
#include "vco/game/data.hpp"

int main(int argc, char **argv) {
    using namespace vco;
    using namespace vco::game;
    try {
        if (argc != 3 || std::string_view(argv[1]) != "bbo-professions") {
            std::cerr << "Usage: vco-content bbo-professions <original RESOURCE directory>\n";
            return 2;
        }
        const auto catalogue =
            BboQuestCatalogue::load(resolve_case(argv[2], "UI/lang/china/mapped/NewTask.idres"));
        if (catalogue.quests().empty())
            throw std::runtime_error("Original profession/story quest catalogue is missing or empty");
        const auto contracts = read_json("data/contracts/bbo-profession-quests.json");
        Json output = Json::array();
        for (const auto &[key, quest] : catalogue.quests()) {
            Json record{{"Group", key.group},           {"Id", key.id},
                        {"Title", quest.title},         {"Description", quest.description},
                        {"Objective", quest.objective}, {"RewardText", quest.reward},
                        {"RewardLinks", Json::array()}, {"ObjectiveLinks", Json::array()},
                        {"ExecutionEnabled", false}};
            const auto append = [](Json &destination, const auto &links) {
                for (const auto &link : links)
                    destination.push_back(
                        {{"Action", link.action}, {"Arguments", link.arguments}, {"Label", link.label}});
            };
            append(record["RewardLinks"], quest.reward_links);
            append(record["ObjectiveLinks"], quest.objective_links);
            for (const auto &contract : contracts)
                if (contract.at("Group") == key.group && contract.at("Id") == key.id)
                    record["VerifiedFacts"] = contract;
            output.push_back(std::move(record));
        }
        std::cout << output.dump(2) << '\n';
    } catch (const std::exception &exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
