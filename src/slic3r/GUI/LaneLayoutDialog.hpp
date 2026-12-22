#ifndef slic3r_LaneLayoutDialog_hpp_
#define slic3r_LaneLayoutDialog_hpp_

#include "MsgDialog.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include <wx/string.h>

namespace Slic3r {

struct LaneLayoutAdvice;

namespace GUI {

// A filament the new order moves, as the Reorder filaments dialog lists it. Slots are 0 based.
struct FilamentMove
{
    size_t      from_slot = 0;
    size_t      to_slot   = 0;
    std::string name;
    std::string colour;
};

// The filaments new_slot_of moves (the new slot of each slot's filament), in slot order, with the name and colour of
// their slot. names and colours have one entry per slot; a missing one is empty.
std::vector<FilamentMove> filament_moves(const std::vector<int>& new_slot_of, const std::vector<std::string>& names,
                                         const std::vector<std::string>& colours);

// The two lines of the notice and the dialog that say what the loaded and the suggested lane layout cost.
wxString lane_layout_cost_lines(const LaneLayoutAdvice& advice);

// Shows what a lane layout advice saves and the filaments it moves. Returns wxID_OK for Apply.
class LaneLayoutDialog : public MsgDialog
{
public:
    LaneLayoutDialog(wxWindow* parent, const LaneLayoutAdvice& advice, const std::vector<FilamentMove>& moves);
};

}} // namespace Slic3r::GUI

#endif // slic3r_LaneLayoutDialog_hpp_
