#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "libslic3r/Config.hpp"
#include "libslic3r/CustomGCode.hpp"
#include "libslic3r/FilamentMixer.hpp"
#include "libslic3r/LaneLayout.hpp"
#include "libslic3r/Model.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/TriangleMesh.hpp"
#include "libslic3r/TriangleSelector.hpp"

#include <cstddef>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace Slic3r;

namespace {

// Four physical slots: an exchange of two and a cycle of three.
const std::vector<int> swap_of_two{ 1, 0, 2, 3 };
const std::vector<int> cycle_of_three{ 1, 2, 0, 3 };

std::vector<int> inverse_of(const std::vector<int> &new_slot_of)
{
    std::vector<int> old_slot_of(new_slot_of.size());
    for (size_t slot = 0; slot < new_slot_of.size(); ++slot)
        old_slot_of[size_t(new_slot_of[slot])] = int(slot);
    return old_slot_of;
}

LaneLayoutAdvice advice_of(const std::vector<int> &lane_of_filament)
{
    LaneLayoutAdvice advice;
    advice.lane_of_filament = lane_of_filament;
    return advice;
}

// A different value in each of the first `count` entries of a slot array: text, numbers, or a pattern of
// flags that no exchange of the first three slots keeps.
void fill_slot_array(DynamicPrintConfig &config, const std::string &key, size_t count)
{
    ConfigOption *option = config.option(key, true);
    REQUIRE(option != nullptr);
    switch (option->type()) {
    case coStrings: {
        auto &values = static_cast<ConfigOptionStrings *>(option)->values;
        values.clear();
        for (size_t slot = 0; slot < count; ++slot)
            values.push_back(key + " " + std::to_string(slot));
        break;
    }
    case coInts: {
        auto &values = static_cast<ConfigOptionInts *>(option)->values;
        values.clear();
        for (size_t slot = 0; slot < count; ++slot)
            values.push_back(int(10 * slot + 1));
        break;
    }
    case coBools: {
        auto &values = static_cast<ConfigOptionBools *>(option)->values;
        values.clear();
        for (size_t slot = 0; slot < count; ++slot)
            values.push_back(slot % 3 == 0);
        break;
    }
    default: FAIL("unexpected type of slot array " << key);
    }
}

std::vector<std::string> slot_values(const DynamicPrintConfig &config, const std::string &key)
{
    return static_cast<const ConfigOptionVectorBase *>(config.option(key))->vserialize();
}

// Flush volumes that differ in every cell of every nozzle block, and in every value of the vector.
DynamicPrintConfig flush_config(size_t filaments, size_t nozzles)
{
    std::vector<double> matrix, pairs;
    for (size_t nozzle = 0; nozzle < nozzles; ++nozzle)
        for (size_t from = 0; from < filaments; ++from)
            for (size_t to = 0; to < filaments; ++to)
                matrix.push_back(from == to ? 0. : double(1000 * nozzle + 10 * from + to));
    for (size_t filament = 0; filament < filaments; ++filament) {
        pairs.push_back(double(100 + filament));
        pairs.push_back(double(200 + filament));
    }
    DynamicPrintConfig config;
    config.set_key_value("flush_volumes_matrix", new ConfigOptionFloats(matrix));
    config.set_key_value("flush_volumes_vector", new ConfigOptionFloats(pairs));
    return config;
}

// Paints slot s (1-based) on s facets of the volume, so that an exchange shows in how many facets each
// slot covers.
void paint_slots(ModelVolume &volume, int slots)
{
    TriangleSelector selector(volume.mesh());
    int              facet = 0;
    for (int slot = 1; slot <= slots; ++slot)
        for (int i = 0; i < slot; ++i)
            selector.set_facet(facet++, EnforcerBlockerType(slot));
    volume.mmu_segmentation_facets.set_data(selector.serialize());
}

void set_slot_options(ModelConfig &config, std::initializer_list<std::pair<const char *, int>> values)
{
    for (const auto &[key, slot] : values)
        config.set(key, slot);
}

size_t painted_facets(const ModelVolume &volume, int slot)
{
    return volume.mmu_segmentation_facets.get_facets_strict(volume, EnforcerBlockerType(slot)).indices.size();
}

} // namespace

TEST_CASE("advised_slot_order moves each filament to the slot of its advised lane", "[FilamentSlotOrder]")
{
    const std::vector<unsigned char> no_mixed;

    CHECK_FALSE(advised_slot_order(advice_of({ 0, 1, 2, 3 }), no_mixed));
    CHECK(advised_slot_order(advice_of(swap_of_two), no_mixed) == swap_of_two);
    CHECK(advised_slot_order(advice_of(cycle_of_three), no_mixed) == cycle_of_three);
    // A lane past the slots, a negative lane, and two filaments in one lane.
    CHECK_FALSE(advised_slot_order(advice_of({ 4, 1, 2, 3 }), no_mixed));
    CHECK_FALSE(advised_slot_order(advice_of({ -1, 1, 2, 3 }), no_mixed));
    CHECK_FALSE(advised_slot_order(advice_of({ 1, 1, 2, 3 }), no_mixed));

    // With nozzles of different sizes the costs behind the advice are not reliable.
    LaneLayoutAdvice different_nozzles    = advice_of(swap_of_two);
    different_nozzles.nozzle_sizes_differ = true;
    CHECK_FALSE(advised_slot_order(different_nozzles, no_mixed));

    // Slot 4 is mixed: the physical slots may exchange, but none may take its place and it may not move.
    const std::vector<unsigned char> last_mixed{ 0, 0, 0, 1 };
    CHECK(advised_slot_order(advice_of(cycle_of_three), last_mixed) == cycle_of_three);
    CHECK_FALSE(advised_slot_order(advice_of({ 3, 1, 2, 0 }), last_mixed));
    // Two mixed slots exchanging.
    CHECK_FALSE(advised_slot_order(advice_of({ 0, 1, 3, 2 }), { 0, 0, 1, 1 }));
    // Flags missing for the last slots mean physical filaments.
    CHECK(advised_slot_order(advice_of({ 0, 3, 2, 1 }), { 0, 0 }) == std::vector<int>{ 0, 3, 2, 1 });
}

TEST_CASE("permute_filament_slot_arrays moves every slot array value with its filament", "[FilamentSlotOrder]")
{
    const std::vector<int> new_slot_of = GENERATE(swap_of_two, cycle_of_three);
    const size_t           slots       = new_slot_of.size();

    DynamicPrintConfig config;
    for (const std::string &key : PresetBundle::filament_slot_keys())
        fill_slot_array(config, key, slots);
    // Arrays shorter than the slots are left alone; a longer one keeps the values past the slots.
    fill_slot_array(config, "filament_colour_type", slots - 1);
    fill_slot_array(config, "filament_map", slots + 1);
    const DynamicPrintConfig before = config;

    PresetBundle::permute_filament_slot_arrays(config, new_slot_of);
    for (const std::string &key : PresetBundle::filament_slot_keys()) {
        const std::vector<std::string> old_values = slot_values(before, key);
        const std::vector<std::string> new_values = slot_values(config, key);
        INFO(key);
        REQUIRE(new_values.size() == old_values.size());
        if (key == "filament_colour_type") {
            CHECK(new_values == old_values);
            continue;
        }
        for (size_t slot = 0; slot < slots; ++slot)
            CHECK(new_values[size_t(new_slot_of[slot])] == old_values[slot]);
        if (key == "filament_map")
            CHECK(new_values.back() == old_values.back());
        CHECK(new_values != old_values);
    }

    PresetBundle::permute_filament_slot_arrays(config, inverse_of(new_slot_of));
    CHECK(config == before);
}

TEST_CASE("permute_flush_volumes moves the flush volumes of every nozzle with their filaments", "[FilamentSlotOrder]")
{
    const std::vector<int> new_slot_of = GENERATE(swap_of_two, cycle_of_three);
    const size_t           filaments = new_slot_of.size(), nozzles = 3;

    DynamicPrintConfig       config = flush_config(filaments, nozzles);
    const DynamicPrintConfig before = config;
    permute_flush_volumes(config, new_slot_of);

    const std::vector<double> &old_matrix = before.option<ConfigOptionFloats>("flush_volumes_matrix")->values;
    const std::vector<double> &new_matrix = config.option<ConfigOptionFloats>("flush_volumes_matrix")->values;
    REQUIRE(new_matrix.size() == old_matrix.size());
    for (size_t nozzle = 0; nozzle < nozzles; ++nozzle)
        for (size_t from = 0; from < filaments; ++from)
            for (size_t to = 0; to < filaments; ++to) {
                const size_t block = nozzle * filaments * filaments;
                INFO("nozzle " << nozzle << " from " << from << " to " << to);
                CHECK(new_matrix[block + size_t(new_slot_of[from]) * filaments + size_t(new_slot_of[to])] ==
                      old_matrix[block + from * filaments + to]);
            }
    const std::vector<double> &old_pairs = before.option<ConfigOptionFloats>("flush_volumes_vector")->values;
    const std::vector<double> &new_pairs = config.option<ConfigOptionFloats>("flush_volumes_vector")->values;
    for (size_t filament = 0; filament < filaments; ++filament) {
        CHECK(new_pairs[2 * size_t(new_slot_of[filament])] == old_pairs[2 * filament]);
        CHECK(new_pairs[2 * size_t(new_slot_of[filament]) + 1] == old_pairs[2 * filament + 1]);
    }

    permute_flush_volumes(config, inverse_of(new_slot_of));
    CHECK(config == before);

    // A matrix that is not whole blocks for the slot count has no cells to tell apart and is left as it is.
    DynamicPrintConfig       odd_matrix = flush_config(filaments + 1, 1);
    const DynamicPrintConfig odd_before = odd_matrix;
    permute_flush_volumes(odd_matrix, new_slot_of);
    CHECK(odd_matrix.option("flush_volumes_matrix")->serialize() == odd_before.option("flush_volumes_matrix")->serialize());
}

TEST_CASE("remap_mixed_components moves the components of the mixed slots with their filaments", "[FilamentSlotOrder]")
{
    const std::vector<unsigned char> is_mixed{ 0, 0, 0, 0, 1, 1 };
    std::vector<std::string>         comps{ "9", "", "", "", "1,3", "2,4" };

    SECTION("An exchange of two filaments")
    {
        remap_mixed_components(is_mixed, comps, filament_slot_relocations(swap_of_two));
        CHECK(comps == std::vector<std::string>{ "9", "", "", "", "2,3", "1,4" });
    }
    SECTION("A cycle of three filaments")
    {
        remap_mixed_components(is_mixed, comps, filament_slot_relocations(cycle_of_three));
        CHECK(comps == std::vector<std::string>{ "9", "", "", "", "2,1", "3,4" });
    }
}

TEST_CASE("remap_filament_slot_options moves every option that names a slot", "[FilamentSlotOrder]")
{
    // 1-based: slot 1 moves to 2, 2 to 3, 3 to 1.
    const std::map<int, int> slots = filament_slot_relocations(cycle_of_three);

    DynamicPrintConfig config;
    config.set_deserialize_strict({ { "outer_wall_filament_id", "1" },
                                    { "inner_wall_filament_id", "2" },
                                    { "sparse_infill_filament_id", "3" },
                                    { "internal_solid_filament_id", "4" },
                                    { "top_surface_filament_id", "0" },
                                    { "bottom_surface_filament_id", "1" },
                                    { "support_filament", "2" },
                                    { "support_interface_filament", "0" },
                                    { "brim_filament_id", "3" },
                                    { "wipe_tower_filament", "1" },
                                    { "toolchange_cyclic_order", " 3, 1,x,2 ,4," },
                                    { "imex_head_filament_map", "0:1,1:3,2:4" },
                                    { "first_layer_print_sequence", "2,1,3" },
                                    { "other_layers_print_sequence_nums", "2" },
                                    { "other_layers_print_sequence", "3,5,2,3,1,6,8,1,4,2" } });
    CHECK(remap_filament_slot_options(config, slots));

    CHECK(config.opt_int("outer_wall_filament_id") == 2);
    CHECK(config.opt_int("inner_wall_filament_id") == 3);
    CHECK(config.opt_int("sparse_infill_filament_id") == 1);
    CHECK(config.opt_int("internal_solid_filament_id") == 4);
    CHECK(config.opt_int("top_surface_filament_id") == 0);
    CHECK(config.opt_int("bottom_surface_filament_id") == 2);
    CHECK(config.opt_int("support_filament") == 3);
    CHECK(config.opt_int("support_interface_filament") == 0);
    CHECK(config.opt_int("brim_filament_id") == 1);
    CHECK(config.opt_int("wipe_tower_filament") == 2);
    CHECK(config.opt_string("toolchange_cyclic_order") == " 1, 2,x,3 ,4,");
    CHECK(config.opt_string("imex_head_filament_map") == "0:2,1:1,2:4");
    CHECK(config.option<ConfigOptionInts>("first_layer_print_sequence")->values == std::vector<int>{ 3, 2, 1 });
    // The layer ranges 3-5 and 6-8 stay.
    CHECK(config.option<ConfigOptionInts>("other_layers_print_sequence")->values == std::vector<int>{ 3, 5, 3, 1, 2, 6, 8, 2, 4, 3 });
    CHECK(config.opt_int("other_layers_print_sequence_nums") == 2);

    // Empty text and the default sequence stay, and nothing is reported changed.
    DynamicPrintConfig defaults;
    defaults.set_deserialize_strict({ { "toolchange_cyclic_order", "" },
                                      { "imex_head_filament_map", "" },
                                      { "first_layer_print_sequence", "0" },
                                      { "support_filament", "0" } });
    const DynamicPrintConfig defaults_before = defaults;
    CHECK_FALSE(remap_filament_slot_options(defaults, slots));
    CHECK(defaults == defaults_before);
}

TEST_CASE("apply_filament_slot_order moves every reference of a model with its filament", "[FilamentSlotOrder]")
{
    Model        model;
    ModelObject *object = model.add_object();
    set_slot_options(object->config, { { "extruder", 1 }, { "support_filament", 2 }, { "support_interface_filament", 3 }, { "brim_filament_id", 3 } });
    ModelVolume *volume = object->add_volume(make_cube(10., 10., 10.));
    set_slot_options(volume->config, { { "sparse_infill_filament_id", 3 }, { "support_filament", 1 } });
    paint_slots(*volume, 3);
    ModelConfig &range = object->layer_config_ranges[{ 0., 2. }];
    set_slot_options(range, { { "extruder", 2 }, { "support_filament", 3 } });
    set_slot_options(model.add_material("material")->config, { { "extruder", 3 }, { "brim_filament_id", 1 } });
    CustomGCode::Info &gcodes = model.plates_custom_gcodes[0];
    gcodes.gcodes = { { 1., CustomGCode::ToolChange, 1, "", "" },
                      { 2., CustomGCode::ColorChange, 2, "", "" },
                      { 3., CustomGCode::PausePrint, 1, "", "" },
                      { 4., CustomGCode::ToolChange, 4, "", "" } };

    // 1-based: slot 1 moves to 2, 2 to 3, 3 to 1.
    apply_filament_slot_order(model, cycle_of_three);

    CHECK(object->config.opt_int("extruder") == 2);
    CHECK(object->config.opt_int("support_filament") == 3);
    CHECK(object->config.opt_int("support_interface_filament") == 1);
    CHECK(object->config.opt_int("brim_filament_id") == 1);
    CHECK(volume->config.opt_int("sparse_infill_filament_id") == 1);
    CHECK(volume->config.opt_int("support_filament") == 2);
    CHECK(range.opt_int("extruder") == 3);
    CHECK(range.opt_int("support_filament") == 1);
    const ModelConfig &material = model.get_material("material")->config;
    CHECK(material.opt_int("extruder") == 1);
    CHECK(material.opt_int("brim_filament_id") == 2);
    CHECK(gcodes.gcodes[0].extruder == 2);
    CHECK(gcodes.gcodes[1].extruder == 3);
    CHECK(gcodes.gcodes[2].extruder == 1);
    CHECK(gcodes.gcodes[3].extruder == 4);

    // Slot s painted s facets: slot 1's facet is now slot 2's, and so on.
    CHECK(painted_facets(*volume, 2) == 1);
    CHECK(painted_facets(*volume, 3) == 2);
    CHECK(painted_facets(*volume, 1) == 3);
}

TEST_CASE("apply_filament_slot_order exchanges the paint of two slots without merging it", "[FilamentSlotOrder]")
{
    Model        model;
    ModelVolume *volume = model.add_object()->add_volume(make_cube(10., 10., 10.));
    paint_slots(*volume, 2);

    apply_filament_slot_order(model, swap_of_two);
    CHECK(painted_facets(*volume, 1) == 2);
    CHECK(painted_facets(*volume, 2) == 1);
}

TEST_CASE("PresetBundle::apply_filament_slot_order moves the filaments of the project and keeps the mixed slots", "[FilamentSlotOrder]")
{
    PresetBundle bundle;
    bundle.set_num_filaments(5, "#000000");
    REQUIRE(bundle.filament_presets.size() == 5);
    bundle.filament_presets = { "A", "B", "C", "D", "Mix" };
    bundle.ams_multi_color_filment = { { "a" }, { "b" }, { "c" }, { "d" }, { "mix" } };
    DynamicPrintConfig &project = bundle.project_config;
    project.option<ConfigOptionStrings>("filament_colour")->values = { "#000001", "#000002", "#000003", "#000004", "#000005" };
    project.option<ConfigOptionBools>("filament_is_mixed", true)->values = { 0, 0, 0, 0, 1 };
    project.option<ConfigOptionStrings>("filament_mixed_components", true)->values = { "", "", "", "", "1,3" };
    project.option<ConfigOptionStrings>("filament_diameter_map", true)->values = { "0.2", "0.4", "0.6", "0.8", "" };
    const DynamicPrintConfig flush = flush_config(5, 1);
    project.apply(flush);

    // 1-based: slot 1 moves to 2, 2 to 3, 3 to 1; the mixed slot 5 stays.
    const std::vector<int> new_slot_of{ 1, 2, 0, 3, 4 };
    bundle.apply_filament_slot_order(new_slot_of);

    CHECK(bundle.filament_presets == std::vector<std::string>{ "C", "A", "B", "D", "Mix" });
    CHECK(bundle.ams_multi_color_filment == std::vector<std::vector<std::string>>{ { "c" }, { "a" }, { "b" }, { "d" }, { "mix" } });
    CHECK(project.option<ConfigOptionStrings>("filament_colour")->values ==
          std::vector<std::string>{ "#000003", "#000001", "#000002", "#000004", "#000005" });
    CHECK(project.option<ConfigOptionStrings>("filament_diameter_map")->values == std::vector<std::string>{ "0.6", "0.2", "0.4", "0.8", "" });
    CHECK(project.option<ConfigOptionStrings>("filament_mixed_components")->values[4] == "2,1");
    CHECK(project.option<ConfigOptionBools>("filament_is_mixed")->values == std::vector<unsigned char>{ 0, 0, 0, 0, 1 });
    // From slot 1 to slot 3 is now from slot 2 to slot 1.
    CHECK(project.option<ConfigOptionFloats>("flush_volumes_matrix")->values[1 * 5 + 0] ==
          flush.option<ConfigOptionFloats>("flush_volumes_matrix")->values[0 * 5 + 2]);
    CHECK(project.option<ConfigOptionFloats>("flush_volumes_vector")->values[2] == flush.option<ConfigOptionFloats>("flush_volumes_vector")->values[0]);
}

TEST_CASE("PresetBundle::apply_filament_slot_order keeps each lane's toolhead on a printer with lane_feeds", "[FilamentSlotOrder]")
{
    PresetBundle        bundle;
    DynamicPrintConfig &printer = bundle.printers.get_edited_preset().config;
    printer.set_num_extruders(4);
    printer.set_key_value("single_extruder_multi_material", new ConfigOptionBool(false));
    printer.set_key_value("lane_feeds", new ConfigOptionString("1,1,2,3,4"));
    bundle.set_num_filaments(5, "#000000");
    const std::vector<int> wiring{ 1, 1, 2, 3, 4 };
    // As a slice writes the toolheads back.
    bundle.project_config.option<ConfigOptionInts>("filament_map")->values = wiring;

    // Filaments 1 and 3 exchange lanes.
    bundle.apply_filament_slot_order({ 2, 1, 0, 3, 4 });

    CHECK(bundle.project_config.option<ConfigOptionInts>("filament_map")->values == wiring);
    CHECK(bundle.full_config().option<ConfigOptionInts>("filament_map")->values == wiring);
}
