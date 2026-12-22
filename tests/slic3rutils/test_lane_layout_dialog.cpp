#include <catch2/catch_test_macros.hpp>

#include "slic3r/GUI/LaneLayoutDialog.hpp"

#include "libslic3r/LaneLayout.hpp"

#include <string>
#include <utility>
#include <vector>

using namespace Slic3r::GUI;

TEST_CASE("the Reorder filaments dialog lists each filament that moves, in slot order, with its slot's name and colour", "[LaneLayout]")
{
    const std::vector<FilamentMove> moves = filament_moves({0, 3, 2, 1}, {"PLA Red", "PLA Blue", "PETG Green", "PLA White"},
                                                           {"#FF0000", "#0000FF", "#00FF00", "#FFFFFF"});
    REQUIRE(moves.size() == 2);
    CHECK(moves[0].from_slot == 1);
    CHECK(moves[0].to_slot == 3);
    CHECK(moves[0].name == "PLA Blue");
    CHECK(moves[0].colour == "#0000FF");
    CHECK(moves[1].from_slot == 3);
    CHECK(moves[1].to_slot == 1);
    CHECK(moves[1].name == "PLA White");
    CHECK(moves[1].colour == "#FFFFFF");

    // A cycle of three moves all three; an order that moves nothing lists none.
    CHECK(filament_moves({1, 2, 0}, {"a", "b", "c"}, {"#1", "#2", "#3"}).size() == 3);
    CHECK(filament_moves({0, 1, 2}, {"a", "b", "c"}, {"#1", "#2", "#3"}).empty());

    // A slot without a name or a colour still gets its row.
    const std::vector<FilamentMove> unnamed = filament_moves({1, 0}, {"a"}, {});
    REQUIRE(unnamed.size() == 2);
    CHECK(unnamed[0].name == "a");
    CHECK(unnamed[1].name.empty());
    CHECK(unnamed[1].colour.empty());
}

TEST_CASE("the lane layout notice and dialog give the costs of both layouts in lane swaps and metres flushed", "[LaneLayout]")
{
    Slic3r::LaneLayoutAdvice advice;
    advice.current.lane_swaps     = 12;
    advice.current.flushed_length = 3456.;
    advice.best.lane_swaps        = 1;
    advice.best.flushed_length    = 240.;
    CHECK(lane_layout_cost_lines(advice) == "Now: 12 lane swaps, 3.5 m flushed\nNew layout: 1 lane swap, 0.2 m flushed");
    std::swap(advice.current, advice.best);
    CHECK(lane_layout_cost_lines(advice) == "Now: 1 lane swap, 0.2 m flushed\nNew layout: 12 lane swaps, 3.5 m flushed");
}
