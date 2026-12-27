#include <wx/wx.h>

namespace
{
class OpenModManFrame : public wxFrame
{
public:
  OpenModManFrame() : wxFrame(nullptr, wxID_ANY, "Open Mod Manager")
  {
    auto* panel = new wxPanel(this);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    auto* explanation = new wxStaticText(panel, wxID_ANY,
      "OMM wxWidgets porting target\n\n"
      "The existing Hub, Channel, Package, Preset, Backup, and dialog workflows "
      "have not been ported yet. This frame establishes the native Linux GUI seam; "
      "it is not a replacement mod manager.");
    sizer->Add(explanation, 1, wxEXPAND | wxALL, 24);
    panel->SetSizer(sizer);

    auto* menuBar = new wxMenuBar;
    auto* fileMenu = new wxMenu;
    fileMenu->Append(wxID_EXIT, "E&xit");
    menuBar->Append(fileMenu, "&File");
    SetMenuBar(menuBar);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Close(); }, wxID_EXIT);

    SetSize(720, 420);
    Centre();
  }
};

class OpenModManApp : public wxApp
{
public:
  bool OnInit() override
  {
    SetAppName("OpenModMan");
    auto* frame = new OpenModManFrame;
    frame->Show();
    return true;
  }
};
}

wxIMPLEMENT_APP(OpenModManApp);
