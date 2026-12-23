#include "LaneLayoutDialog.hpp"

#include "GUI.hpp"
#include "I18N.hpp"
#include "MsgDialog.hpp"
#include "format.hpp"
#include "wxExtensions.hpp"

#include "libslic3r/LaneLayout.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include <wx/bitmap.h>
#include <wx/defs.h>
#include <wx/font.h>
#include <wx/gdicmn.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/string.h>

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

wxString lane_layout_cost_lines(const LaneLayoutAdvice& advice)
{
    const auto metres = [](const LaneLayoutCost& cost) { return wxString::Format("%.1f", cost.flushed_length / 1000.); };
    // TRN What the loaded lane layout costs. %1% is the number of lane swaps, %2% a filament length in metres.
    return format_wxstr(_L_PLURAL("Now: %1% lane swap, %2% m flushed", "Now: %1% lane swaps, %2% m flushed", advice.current.lane_swaps),
                        advice.current.lane_swaps, metres(advice.current)) + "\n" +
           // TRN What the suggested lane layout costs. %1% is the number of lane swaps, %2% a filament length in metres.
           format_wxstr(_L_PLURAL("New layout: %1% lane swap, %2% m flushed", "New layout: %1% lane swaps, %2% m flushed", advice.best.lane_swaps),
                        advice.best.lane_swaps, metres(advice.best));
}

LaneLayoutDialog::LaneLayoutDialog(wxWindow* parent, const LaneLayoutAdvice& advice, const std::vector<FilamentMove>& moves)
    : MsgDialog(parent, _L("Reorder filaments"), wxEmptyString, wxOK | wxCANCEL | wxICON_INFORMATION)
{
    // One text size, the one MessageDialog shows its message in.
    const wxFont text_font = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
    const auto   add_text  = [this, &text_font](wxSizer* sizer, const wxString& text, int flags) {
        auto* label = new wxStaticText(this, wxID_ANY, text);
        label->SetFont(text_font);
        sizer->Add(label, 0, flags);
        return label;
    };
    const int text_width  = FromDIP(400);
    const int section_gap = FromDIP(16);

    add_text(content_sizer, lane_layout_cost_lines(advice), wxEXPAND)->Wrap(text_width);
    content_sizer->AddSpacer(section_gap);

    const int swatch = FromDIP(16); // as in the rows of the filament combo
    auto*     rows   = new wxFlexGridSizer(3, FromDIP(6), FromDIP(10));
    for (const FilamentMove& move : moves) {
        const wxBitmap* bitmap = get_extruder_color_icon(move.colour.empty() ? "#D9D9D9" : move.colour, std::to_string(move.from_slot + 1),
                                                         swatch, swatch);
        rows->Add(new wxStaticBitmap(this, wxID_ANY, bitmap != nullptr ? *bitmap : wxNullBitmap), 0, wxALIGN_CENTER_VERTICAL);
        add_text(rows, from_u8(move.name), wxALIGN_CENTER_VERTICAL);
        // TRN %1% is the filament slot a filament is in, %2% the slot it moves to.
        add_text(rows, format_wxstr(_L("Slot %1% → Slot %2%"), move.from_slot + 1, move.to_slot + 1), wxALIGN_CENTER_VERTICAL);
    }
    content_sizer->Add(rows, 0, wxLEFT, FromDIP(10));
    content_sizer->AddSpacer(section_gap);

    add_text(content_sizer,
             _L("Clicking Apply changes the filament order in the filaments list while preserving color painting. "
                "Load the spools to match the new order in the filaments list before printing."),
             wxEXPAND)->Wrap(text_width);
    content_sizer->AddSpacer(FromDIP(6)); // as between the filament rows
    add_text(content_sizer,
             _L("To keep the filament order instead, click Cancel, move the spools, "
                "then remap the lanes on the printer to match and sync."),
             wxEXPAND)->Wrap(text_width);

    SetButtonLabel(wxID_OK, _L("Apply"));
    SetButtonLabel(wxID_CANCEL, _L("Cancel"), true); // the safe choice gets the focus

    finalize();
}

}} // namespace Slic3r::GUI
