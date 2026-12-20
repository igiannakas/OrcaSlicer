#include "LaneLayoutDialog.hpp"

#include "GUI.hpp"
#include "I18N.hpp"
#include "format.hpp"
#include "wxExtensions.hpp"
#include "Widgets/Label.hpp"

#include "libslic3r/LaneLayout.hpp"

#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>

namespace Slic3r { namespace GUI {

std::vector<FilamentMove> filament_moves(const std::vector<int>& new_slot_of, const std::vector<std::string>& names,
                                         const std::vector<std::string>& colours)
{
    const auto of_slot = [](const std::vector<std::string>& values, size_t slot) { return slot < values.size() ? values[slot] : std::string(); };
    std::vector<FilamentMove> moves;
    for (size_t slot = 0; slot < new_slot_of.size(); ++slot)
        if (new_slot_of[slot] != int(slot))
            moves.push_back({slot, size_t(new_slot_of[slot]), of_slot(names, slot), of_slot(colours, slot)});
    return moves;
}

wxString lane_layout_cost_text(const LaneLayoutCost& cost)
{
    // TRN Part of the lane layout advice. %1% is a number of lane swaps, %2% a length in metres.
    return format_wxstr(_L_PLURAL("%1% lane swap, %2% m flushed", "%1% lane swaps, %2% m flushed", cost.lane_swaps), cost.lane_swaps,
                        wxString::Format("%.1f", cost.flushed_length / 1000.));
}

LaneLayoutDialog::LaneLayoutDialog(wxWindow* parent, const LaneLayoutAdvice& advice, const std::vector<FilamentMove>& moves)
    : MsgDialog(parent, _L("Reorder filaments"), wxEmptyString, wxOK | wxCANCEL | wxICON_INFORMATION)
{
    const int text_width = FromDIP(400);

    // TRN %1% and %2% are like "12 lane swaps, 3.4 m flushed": the print as it is, then with the filaments moved.
    auto* saving = new wxStaticText(this, wxID_ANY, format_wxstr(_L("Now: %1%. With the new order: %2%."),
                                                                 lane_layout_cost_text(advice.current), lane_layout_cost_text(advice.best)));
    saving->SetFont(Label::Body_13);
    saving->Wrap(text_width);
    content_sizer->Add(saving, 0, wxEXPAND);
    content_sizer->AddSpacer(FromDIP(10));

    const int swatch = FromDIP(20);
    auto*     rows   = new wxFlexGridSizer(3, FromDIP(6), FromDIP(10));
    for (const FilamentMove& move : moves) {
        const wxBitmap* bitmap = get_extruder_color_icon(move.colour.empty() ? "#D9D9D9" : move.colour, std::to_string(move.from_slot + 1),
                                                         swatch, swatch);
        rows->Add(new wxStaticBitmap(this, wxID_ANY, bitmap != nullptr ? *bitmap : wxNullBitmap), 0, wxALIGN_CENTER_VERTICAL);
        auto* name = new wxStaticText(this, wxID_ANY, from_u8(move.name));
        name->SetFont(Label::Body_13);
        rows->Add(name, 0, wxALIGN_CENTER_VERTICAL);
        // TRN %1% is the filament slot a filament is in, %2% the slot it moves to.
        auto* slots = new wxStaticText(this, wxID_ANY, format_wxstr(_L("Slot %1% → Slot %2%"), move.from_slot + 1, move.to_slot + 1));
        slots->SetFont(Label::Body_13);
        rows->Add(slots, 0, wxALIGN_CENTER_VERTICAL);
    }
    content_sizer->Add(rows, 0, wxLEFT, FromDIP(10));
    content_sizer->AddSpacer(FromDIP(10));

    auto* effect = new wxStaticText(this, wxID_ANY,
                                    _L("Clicking Apply changes the filament order in the filaments list while preserving color painting. "
                                       "Load the spools to match the new order in the filaments list before printing."));
    effect->SetFont(Label::Body_12);
    effect->Wrap(text_width);
    content_sizer->Add(effect, 0, wxEXPAND);

    SetButtonLabel(wxID_OK, _L("Apply"));
    SetButtonLabel(wxID_CANCEL, _L("Cancel"), true); // the safe choice gets the focus

    finalize();
}

}} // namespace Slic3r::GUI
