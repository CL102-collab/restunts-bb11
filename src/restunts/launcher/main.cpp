#include <wx/wx.h>
#include <wx/dirdlg.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/scrolwin.h>
#include <wx/process.h>
#include <wx/sstream.h>
#include <wx/statbox.h>
#include <wx/statline.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>
#include "options.h"
#include "controller_bindings_dialog.h"
#include "game_data.h"
#include "editor_open.h"
#include "multi_replay_dialog.h"
#include "../c/replay/multi_replay_manifest.h"
#include <cstdio>
#ifdef __WXQT__
#include <QtGui/QKeyEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>
#endif

static const legacy_char LAUNCHER_TITLE[] = "Chocolate Stunts";
static const legacy_char LAUNCHER_APP_NAME[] = "Restunts";
static const legacy_char DATA_DIRECTORY_OPTION[] = "--data-dir";
static const legacy_char GAME_OPTION[] = "--game";
static const legacy_char WAIT_FOR_GAME_OPTION[] = "--wait-for-game";
static const legacy_char TRACK_EDITOR_OPTION[] = "--track-editor";
static const legacy_char ROM_INVENTORY_OPTION[] = "--list-mt-32-roms";
#ifdef __WXMSW__
static const legacy_char GAME_FILENAME[] = "restunts.exe";
static const legacy_char GENGHOST_GUI_FILENAME[] = "genghost-gui.exe";
#else
static const legacy_char GAME_FILENAME[] = "restunts";
static const legacy_char GENGHOST_GUI_FILENAME[] = "genghost-gui";
#endif

static const legacy_int FIRST_ARGUMENT = 1;
static const legacy_int LAUNCHER_SUCCESS = 0;
static const legacy_int LAUNCHER_FAILURE = 1;
static const legacy_int PROCESS_START_FAILURE = 0;
static const legacy_int SYNCHRONOUS_PROCESS_START_FAILURE = -1;
static const legacy_int FIXED_LAYOUT = 0;
static const legacy_int GROW_LAYOUT = 1;
static const legacy_int OPTION_COLUMNS = 2;
static const legacy_int OUTER_BORDER = 16;
static const legacy_int CONTROL_SPACING = 8;
static const legacy_int SCROLL_STEP = 16;
static const legacy_int CONTENT_WIDTH = 560;
static const legacy_int INITIAL_DIALOG_EXTRA_SIZE = 10;
static const legacy_int MINIMUM_DIALOG_HEIGHT = 320;
static const legacy_int VISIBLE_SCREEN_NUMERATOR = 9;
static const legacy_int VISIBLE_SCREEN_DENOMINATOR = 10;

#ifdef __WXQT__
class LauncherPopupFilter : public QObject
{
	protected:
	legacy_bool eventFilter(QObject *, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		if (type != QEvent::ShortcutOverride && type != QEvent::KeyPress &&
			type != QEvent::KeyRelease) {
			return false;
		}
		const QKeyEvent *key = static_cast<QKeyEvent *>(event);
		if (key->key() != Qt::Key_Escape) {
			return false;
		}
		if (type == QEvent::KeyRelease) {
			popup_escape_pending_ = false;
			return false;
		}
		if (popup_escape_pending_) {
			if (type == QEvent::KeyPress) {
				popup_escape_pending_ = false;
			}
			event->accept();
			return true;
		}
		QWidget *popup = QApplication::activePopupWidget();
		if (!popup) {
			return false;
		}
		// Keep Escape from reaching the main dialog after closing a Qt popup.
		popup_escape_pending_ = type == QEvent::ShortcutOverride;
		popup->close();
		event->accept();
		return true;
	}

	private:
	legacy_bool popup_escape_pending_ = false;
};

#endif
static wxString initial_folder(const wxString &game)
{
	const wxString current = wxGetCwd();
	const wxString game_directory = wxFileName(game).GetPath();
	const wxString candidates[] = {current, wxFileName(current, "stunts").GetFullPath(),
								   game_directory,
								   wxFileName(game_directory, "stunts").GetFullPath(),
								   wxFileName(game_directory, "../../stunts").GetFullPath()};
	for (const wxString &candidate : candidates) {
		if (launcher_validate_game_data(candidate).empty()) {
			return candidate;
		}
	}
	return current;
}

static wxString create_multi_replay_manifest(const std::vector<wxString> &replays)
{
	wxLogNull quiet;
	wxFFile file;
	const wxString name = wxFileName::CreateTempFileName("restunts-multi-replay-", &file);
	if (name.empty()) {
		return wxEmptyString;
	}
	wxFileName path(name);
	legacy_bool written =
		path.MakeAbsolute() && file.Write(MULTI_REPLAY_MANIFEST_HEADER, wxConvUTF8);
	for (const wxString &replay : replays) {
		const wxScopedCharBuffer utf8 = replay.utf8_str();
		const size_t path_size = utf8.length() + 1U;
		written =
			written && utf8.data() != nullptr && file.Write(utf8.data(), path_size) == path_size;
	}
	if (!file.Close() || !written) {
		wxRemoveFile(name);
		return wxEmptyString;
	}
	return path.GetFullPath();
}

class LauncherDialog : public wxDialog
{
	public:
	LauncherDialog(const wxString &game, const wxString &folder_override, legacy_bool wait_for_game)
		: wxDialog(nullptr, wxID_ANY, LAUNCHER_TITLE, wxDefaultPosition, wxDefaultSize,
				   wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
		  game_(game), settings_path_(launcher_settings_path()), wait_for_game_(wait_for_game)
	{
		{
			wxLogNull quiet;
			launcher_read_options(settings_path_, options_);
		}
		if (!folder_override.empty()) {
			options_.folder = folder_override;
		} else if (options_.folder.empty()) {
			options_.folder = initial_folder(game_);
		}
		const legacy_int border = FromDIP(OUTER_BORDER);
		const legacy_int spacing = FromDIP(CONTROL_SPACING);
		wxBoxSizer *layout = new wxBoxSizer(wxVERTICAL);
		wxScrolledWindow *content = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition,
														 wxDefaultSize, wxHSCROLL | wxVSCROLL);
		content_ = content;
		const legacy_int scroll_step = FromDIP(SCROLL_STEP);
		content->SetScrollRate(scroll_step, scroll_step);
		wxBoxSizer *fields = new wxBoxSizer(wxVERTICAL);
		fields->Add(
			new wxStaticText(content, wxID_ANY, "Choose your Broderbund Stunts 1.1 game folder."),
			FIXED_LAYOUT, wxLEFT | wxRIGHT | wxTOP, border);
		wxBoxSizer *folder_row = new wxBoxSizer(wxHORIZONTAL);
		folder_ = new wxTextCtrl(content, wxID_ANY, options_.folder);
		folder_->SetName("Game data folder");
		folder_row->Add(folder_, GROW_LAYOUT, wxEXPAND | wxRIGHT, spacing);
		wxButton *browse = new wxButton(content, wxID_OPEN, "&Browse...");
		folder_row->Add(browse, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL);
		fields->Add(folder_row, FIXED_LAYOUT, wxEXPAND | wxALL, border);

		wxBoxSizer *columns = new wxBoxSizer(wxHORIZONTAL);
		wxBoxSizer *left_column = new wxBoxSizer(wxVERTICAL);
		wxBoxSizer *right_column = new wxBoxSizer(wxVERTICAL);
		columns->Add(left_column, GROW_LAYOUT, wxEXPAND);
		columns->AddSpacer(border);
		columns->Add(right_column, GROW_LAYOUT, wxEXPAND);
		fields->Add(columns, FIXED_LAYOUT, wxEXPAND | wxLEFT | wxRIGHT, border);

		add_group(content, left_column, "Startup options", LAUNCHER_SKIP_INTRO,
				  LAUNCHER_SKIP_INTRO + 1);
		add_input_group(content, left_column);
		add_group(content, left_column, "Driving rules", LAUNCHER_POWER_GEAR, LAUNCHER_OPTION_COUNT,
				  true);

		add_sound_group(content, right_column);
		wxStaticBoxSizer *graphics = new wxStaticBoxSizer(wxVERTICAL, content, "Graphics settings");
		wxFlexGridSizer *graphics_grid = new wxFlexGridSizer(OPTION_COLUMNS, spacing, border);
		graphics_grid->Add(new wxStaticText(graphics->GetStaticBox(), wxID_ANY, "Video mode"),
						   FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL);
		video_mode_ = new wxChoice(graphics->GetStaticBox(), wxID_ANY);
		for (const LauncherVideoDefinition &mode : launcher_video_definitions) {
			video_mode_->Append(mode.label);
		}
		video_mode_->SetSelection(options_.video_mode);
		graphics_grid->Add(video_mode_, FIXED_LAYOUT, wxEXPAND);
		add_option(graphics->GetStaticBox(), graphics_grid, LAUNCHER_FULLSCREEN);
		add_option(graphics->GetStaticBox(), graphics_grid, LAUNCHER_WIDESCREEN);
		add_option(graphics->GetStaticBox(), graphics_grid, LAUNCHER_SHOW_FPS);
		add_option(graphics->GetStaticBox(), graphics_grid, LAUNCHER_SHOW_MPH);
		add_option(graphics->GetStaticBox(), graphics_grid, LAUNCHER_SHOW_DASHBOARD);
		add_option(graphics->GetStaticBox(), graphics_grid, LAUNCHER_MULTI_CORE);
		graphics->Add(graphics_grid, FIXED_LAYOUT, wxEXPAND | wxALL, spacing);
		wxBoxSizer *hypervision_row = new wxBoxSizer(wxHORIZONTAL);
		hypervision_row->Add(
			new wxStaticText(graphics->GetStaticBox(), wxID_ANY, "HyperVision (F12, Shift+F12)"),
			FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL | wxRIGHT, border);
		hypervision_ = new wxChoice(graphics->GetStaticBox(), wxID_ANY);
		for (const LauncherHyperVision &preset : launcher_hypervision_definitions) {
			hypervision_->Append(preset.label);
		}
		hypervision_->SetSelection(options_.hypervision);
		hypervision_row->Add(hypervision_, GROW_LAYOUT, wxALIGN_CENTER_VERTICAL);
		graphics->Add(hypervision_row, FIXED_LAYOUT, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM,
					  spacing);
		right_column->Add(graphics, FIXED_LAYOUT, wxEXPAND | wxBOTTOM, border);
		content->SetSizer(fields);
		content->FitInside();
		layout->Add(content, GROW_LAYOUT, wxEXPAND);
		status_ = new wxStaticText(this, wxID_ANY,
								   "Settings are saved for your user when you start the game.");
		status_->Wrap(FromDIP(CONTENT_WIDTH));
		layout->Add(status_, FIXED_LAYOUT, wxEXPAND | wxLEFT | wxRIGHT, border);
		layout->Add(new wxStaticLine(this), FIXED_LAYOUT, wxEXPAND | wxLEFT | wxRIGHT | wxTOP,
					border);
		const wxRect screen = wxGetClientDisplayRect();
		const legacy_int maximum_width =
			screen.width * VISIBLE_SCREEN_NUMERATOR / VISIBLE_SCREEN_DENOMINATOR;
		const legacy_int maximum_height =
			screen.height * VISIBLE_SCREEN_NUMERATOR / VISIBLE_SCREEN_DENOMINATOR;
		wxBoxSizer *tools = new wxBoxSizer(wxHORIZONTAL);
		wxButton *generator = new wxButton(this, wxID_ANY, "&Ghost generator...");
		generator->SetToolTip("Open the ghost generator and choose its game folder there.");
		tools->Add(generator, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL | wxRIGHT, spacing);
		wxButton *editor = new wxButton(this, wxID_ANY, "&Track editor...");
		editor->SetToolTip("Open the track editor in your default browser.");
		tools->Add(editor, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL | wxRIGHT, spacing);
		wxButton *multi_replay = new wxButton(this, wxID_ANY, "&Multi-replay...");
		tools->Add(multi_replay, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL | wxRIGHT, spacing);
		wxSizer *start_or_cancel = CreateButtonSizer(wxOK | wxCANCEL);
		wxButton *start = static_cast<wxButton *>(FindWindow(wxID_OK));
		start->SetLabel("&Start game");
		start->SetDefault();
		const legacy_bool compact =
			tools->CalcMin().x + start_or_cancel->CalcMin().x + 2 * border > maximum_width;
		wxBoxSizer *buttons = new wxBoxSizer(compact ? wxVERTICAL : wxHORIZONTAL);
		if (compact) {
			buttons->Add(tools, FIXED_LAYOUT, wxBOTTOM, spacing);
			buttons->Add(start_or_cancel, FIXED_LAYOUT, wxALIGN_RIGHT);
		} else {
			buttons->Add(tools, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL);
			buttons->AddStretchSpacer(GROW_LAYOUT);
			buttons->Add(start_or_cancel, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL);
		}
		layout->Add(buttons, FIXED_LAYOUT, wxEXPAND | wxALL, border);
		SetSizer(layout);
		const wxSize fields_minimum = fields->CalcMin();
		const wxSize footer_minimum = layout->CalcMin();
		const legacy_int width =
			wxMin(wxMax(wxMax(fields_minimum.x, footer_minimum.x), FromDIP(CONTENT_WIDTH)),
				  maximum_width);
		const legacy_int height = wxMin(fields_minimum.y + footer_minimum.y, maximum_height);
		const legacy_int extra_size = FromDIP(INITIAL_DIALOG_EXTRA_SIZE);
		SetClientSize(wxMin(width + extra_size, maximum_width),
					  wxMin(height + extra_size, maximum_height));
		SetMinSize(wxSize(width, wxMin(height, FromDIP(MINIMUM_DIALOG_HEIGHT))));
		Centre();
		folder_->SetFocus();
		browse->Bind(wxEVT_BUTTON, &LauncherDialog::browse_folder, this);
		generator->Bind(wxEVT_BUTTON, &LauncherDialog::start_generator, this);
		editor->Bind(wxEVT_BUTTON, &LauncherDialog::open_track_editor, this);
		multi_replay->Bind(wxEVT_BUTTON, &LauncherDialog::open_multi_replay, this);
		Bind(wxEVT_BUTTON, &LauncherDialog::start_game, this, wxID_OK);
		update_sound_controls();
#ifdef __WXQT__
		Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Close(); }, wxID_CANCEL);
		Bind(wxEVT_SHOW, [this](wxShowEvent &event) {
			// Qt rejection hides modeless dialogs without sending a close event.
			if (!event.IsShown() && !IsIconized() && !starting_program_) {
				wxTheApp->ExitMainLoop();
			}
			event.Skip();
		});
		Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) {
			Hide();
			wxTheApp->ExitMainLoop();
		});
#endif
	}

	legacy_int game_exit_code() const
	{
		return game_exit_code_;
	}

	private:
	void add_option(wxWindow *parent, wxSizer *layout, legacy_int index)
	{
		const LauncherOptionDefinition &definition = launcher_option_definitions[index];
		checks_[index] = new wxCheckBox(parent, wxID_ANY, definition.label);
		checks_[index]->SetValue(definition.checked_for_value(options_.enabled[index]));
		if (definition.description != nullptr) {
			checks_[index]->SetToolTip(definition.description);
		}
		layout->Add(checks_[index], FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL);
	}

	void add_group(wxWindow *parent, wxSizer *layout, const wxString &label, legacy_int first,
				   legacy_int end, legacy_bool show_rule_details = false)
	{
		const legacy_int spacing = FromDIP(CONTROL_SPACING);
		wxStaticBoxSizer *group = new wxStaticBoxSizer(wxVERTICAL, parent, label);
		wxWindow *box = group->GetStaticBox();
		wxFlexGridSizer *grid = new wxFlexGridSizer(OPTION_COLUMNS, spacing, FromDIP(OUTER_BORDER));
		for (legacy_int index = first; index < end; ++index) {
			add_option(box, grid, index);
		}
		group->Add(grid, FIXED_LAYOUT, wxEXPAND | wxALL, spacing);
		if (show_rule_details) {
			group->Add(new wxStaticText(box, wxID_ANY,
										"Unchecked fixes keep the original driving behavior."),
					   FIXED_LAYOUT, wxLEFT | wxRIGHT | wxBOTTOM, spacing);
			wxButton *details = new wxButton(box, wxID_ANY, "Show rule meanings...");
			details->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
				wxMessageBox(launcher_driving_rule_descriptions(), "Driving rules", wxOK, this);
			});
			group->Add(details, FIXED_LAYOUT, wxLEFT | wxRIGHT | wxBOTTOM, spacing);
		}
		layout->Add(group, FIXED_LAYOUT, wxEXPAND | wxBOTTOM, FromDIP(OUTER_BORDER));
	}

	void add_input_group(wxWindow *parent, wxSizer *layout)
	{
		const legacy_int spacing = FromDIP(CONTROL_SPACING);
		wxStaticBoxSizer *group = new wxStaticBoxSizer(wxVERTICAL, parent, "Input settings");
		wxWindow *box = group->GetStaticBox();
		wxBoxSizer *method_row = new wxBoxSizer(wxHORIZONTAL);
		method_row->Add(new wxStaticText(box, wxID_ANY, "Input method"), FIXED_LAYOUT,
						wxALIGN_CENTER_VERTICAL | wxRIGHT, spacing);
		input_method_ = new wxChoice(box, wxID_ANY);
		input_method_->SetName("Input method");
		for (const LauncherInputDefinition &method : launcher_input_definitions) {
			input_method_->Append(method.label);
		}
		input_method_->SetSelection(options_.input_method);
		method_row->Add(input_method_, GROW_LAYOUT, wxEXPAND);
		group->Add(method_row, FIXED_LAYOUT, wxEXPAND | wxALL, spacing);

		wxBoxSizer *vibration_row = new wxBoxSizer(wxHORIZONTAL);
		add_option(box, vibration_row, LAUNCHER_VIBRATION);
		vibration_row->AddStretchSpacer();
		wxButton *bindings = new wxButton(box, wxID_ANY, "Controller bindings...");
		vibration_row->Add(bindings, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL | wxLEFT, spacing);
		bindings->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
			if (launcher_edit_controller_bindings(this, settings_path_,
												  options_.controller_bindings)) {
				set_status("Controller bindings saved.");
			}
		});
		group->Add(vibration_row, FIXED_LAYOUT, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, spacing);

		wxBoxSizer *virtual_keyboard_row = new wxBoxSizer(wxHORIZONTAL);
		add_option(box, virtual_keyboard_row, LAUNCHER_VIRTUAL_KEYBOARD);
		group->Add(virtual_keyboard_row, FIXED_LAYOUT, wxLEFT | wxRIGHT | wxBOTTOM, spacing);
		layout->Add(group, FIXED_LAYOUT, wxEXPAND | wxBOTTOM, FromDIP(OUTER_BORDER));
	}

	void add_sound_group(wxWindow *parent, wxSizer *layout)
	{
		const legacy_int spacing = FromDIP(CONTROL_SPACING);
		wxStaticBoxSizer *group = new wxStaticBoxSizer(wxVERTICAL, parent, "Sound settings");
		wxWindow *box = group->GetStaticBox();
		wxBoxSizer *mode_row = new wxBoxSizer(wxHORIZONTAL);
		mode_row->Add(new wxStaticText(box, wxID_ANY, "Sound mode"), FIXED_LAYOUT,
					  wxALIGN_CENTER_VERTICAL | wxRIGHT, spacing);
		sound_mode_ = new wxChoice(box, wxID_ANY);
		for (const LauncherSoundDefinition &mode : launcher_sound_definitions) {
			sound_mode_->Append(mode.label);
		}
		sound_mode_->SetSelection(options_.sound_mode);
		mode_row->Add(sound_mode_, GROW_LAYOUT, wxEXPAND);
		group->Add(mode_row, FIXED_LAYOUT, wxEXPAND | wxALL, spacing);

		mt32_fields_ = new wxPanel(box, wxID_ANY);
		wxBoxSizer *rom_fields = new wxBoxSizer(wxVERTICAL);
		rom_fields->Add(
			new wxStaticText(mt32_fields_, wxID_ANY, "Choose your MT-32 ROM folder path."),
			FIXED_LAYOUT, wxEXPAND | wxBOTTOM, spacing);
		wxBoxSizer *folder_row = new wxBoxSizer(wxHORIZONTAL);
		rom_folder_ = new wxTextCtrl(mt32_fields_, wxID_ANY, options_.mt32_rom_folder,
									 wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
		rom_folder_->SetName("MT-32 ROM folder");
		folder_row->Add(rom_folder_, GROW_LAYOUT, wxEXPAND | wxRIGHT, spacing);
		wxButton *browse = new wxButton(mt32_fields_, wxID_ANY, "Browse...");
		folder_row->Add(browse, FIXED_LAYOUT, wxALIGN_CENTER_VERTICAL);
		rom_fields->Add(folder_row, FIXED_LAYOUT, wxEXPAND | wxBOTTOM, spacing);
		wxBoxSizer *set_row = new wxBoxSizer(wxHORIZONTAL);
		set_row->Add(new wxStaticText(mt32_fields_, wxID_ANY, "ROM set"), FIXED_LAYOUT,
					 wxALIGN_CENTER_VERTICAL | wxRIGHT, spacing);
		rom_set_ = new wxChoice(mt32_fields_, wxID_ANY);
		rom_set_->SetName("MT-32 ROM set");
		set_row->Add(rom_set_, GROW_LAYOUT, wxEXPAND);
		rom_fields->Add(set_row, FIXED_LAYOUT, wxEXPAND | wxBOTTOM, spacing);
		rom_status_ = new wxStaticText(mt32_fields_, wxID_ANY, wxEmptyString);
		rom_fields->Add(rom_status_, FIXED_LAYOUT, wxEXPAND);
		mt32_fields_->SetSizer(rom_fields);
		group->Add(mt32_fields_, FIXED_LAYOUT, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, spacing);
		wxBoxSizer *music_row = new wxBoxSizer(wxHORIZONTAL);
		add_option(box, music_row, LAUNCHER_NEW_MIDI);
		group->Add(music_row, FIXED_LAYOUT, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, spacing);
		checks_[LAUNCHER_NEW_MIDI]->SetToolTip(
			"Use OGG recordings for music; the selected sound mode still supplies sound effects.");
		layout->Add(group, FIXED_LAYOUT, wxEXPAND | wxBOTTOM, FromDIP(OUTER_BORDER));

		sound_mode_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) { update_sound_controls(); });
		browse->Bind(wxEVT_BUTTON, &LauncherDialog::browse_rom_folder, this);
		rom_folder_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { refresh_rom_inventory(); });
		rom_folder_->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &event) {
			if (sound_mode_->GetSelection() == LAUNCHER_SOUND_MT32 &&
				rom_folder_->GetValue() != scanned_rom_folder_) {
				refresh_rom_inventory();
			}
			event.Skip();
		});
		mt32_fields_->Show(options_.sound_mode == LAUNCHER_SOUND_MT32);
		rom_set_->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
			const legacy_int selected = rom_set_->GetSelection();
			if (selected >= 0 && static_cast<size_t>(selected) < rom_sets_.size()) {
				options_.mt32_model = rom_sets_[selected].id;
				set_rom_status("The selected ROM set will be used when you start the game.");
			}
		});
	}

	void layout_rom_controls()
	{
		content_->Layout();
		content_->FitInside();
		Layout();
	}

	void set_rom_status(const wxString &message)
	{
		rom_status_->SetLabel(message);
		rom_status_->Wrap(mt32_fields_->GetClientSize().x);
		mt32_fields_->Layout();
		layout_rom_controls();
	}

	void update_sound_controls()
	{
		const legacy_bool mt32 = sound_mode_->GetSelection() == LAUNCHER_SOUND_MT32;
		mt32_fields_->Show(mt32);
		layout_rom_controls();
		if (mt32) {
			refresh_rom_inventory();
		}
	}

	void browse_rom_folder(wxCommandEvent &)
	{
		wxDirDialog chooser(this, "Choose the MT-32 ROM folder", rom_folder_->GetValue(),
							wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
		if (chooser.ShowModal() == wxID_OK) {
			rom_folder_->ChangeValue(chooser.GetPath());
			refresh_rom_inventory();
		}
	}

	legacy_bool refresh_rom_inventory()
	{
		const legacy_int old_selection = rom_set_->GetSelection();
		if (old_selection >= 0 && static_cast<size_t>(old_selection) < rom_sets_.size()) {
			options_.mt32_model = rom_sets_[old_selection].id;
		}
		rom_set_->Clear();
		rom_set_->Disable();
		rom_sets_.clear();
		scanned_rom_folder_.clear();
		wxString error;
		wxFileName directory = wxFileName::DirName(rom_folder_->GetValue());
		if (rom_folder_->GetValue().empty()) {
			error = "Choose a ROM folder containing compatible control and PCM ROM images.";
		} else if (!directory.MakeAbsolute() || !directory.DirExists()) {
			error = "The selected MT-32 ROM folder does not exist.";
		} else if (!wxFileName::IsFileExecutable(game_)) {
			error = "Cannot inspect ROMs because the game executable is missing: " + game_;
		} else {
			const wxString path = directory.GetPath();
			const wxString inventory_argument = ROM_INVENTORY_OPTION;
			const wxChar *arguments[] = {game_.c_str(), inventory_argument.c_str(), path.c_str(),
										 nullptr};
			wxProcess process;
			process.Redirect();
			legacy_s64 result;
			{
				wxBusyCursor busy;
				wxLogNull quiet;
				result = wxExecute(arguments, wxEXEC_SYNC | wxEXEC_NOEVENTS | wxEXEC_HIDE_CONSOLE,
								   &process);
			}
			wxStringOutputStream output;
			wxStringOutputStream errors;
			if (process.GetInputStream() != nullptr) {
				process.GetInputStream()->Read(output);
			}
			if (process.GetErrorStream() != nullptr) {
				process.GetErrorStream()->Read(errors);
			}
			if (result != LAUNCHER_SUCCESS) {
				error = errors.GetString();
				if (error.empty()) {
					error = "Cannot inspect ROMs using the game executable: " + game_;
				}
			} else if (launcher_parse_rom_inventory(output.GetString(), rom_sets_, error)) {
				scanned_rom_folder_ = path;
				rom_folder_->ChangeValue(path);
				for (const LauncherRomSet &set : rom_sets_) {
					rom_set_->Append(set.label);
				}
				legacy_int selected = wxNOT_FOUND;
				for (size_t index = 0; index < rom_sets_.size(); ++index) {
					if (rom_sets_[index].id == options_.mt32_model) {
						selected = static_cast<legacy_int>(index);
						break;
					}
				}
				if (selected == wxNOT_FOUND && rom_sets_.size() == 1U) {
					selected = 0;
				}
				rom_set_->SetSelection(selected);
				rom_set_->Enable(!rom_sets_.empty());
				if (selected != wxNOT_FOUND) {
					options_.mt32_model = rom_sets_[selected].id;
				}
				if (!rom_sets_.empty()) {
					error = selected == wxNOT_FOUND
								? "Several ROM sets were found. Choose the one you want to use."
								: "The selected ROM set will be used when you start the game.";
				} else if (error.empty()) {
					error = "No complete compatible ROM set was found in this folder.";
				}
			}
		}
		set_rom_status(error);
		return !rom_sets_.empty();
	}

	void set_status(const wxString &message)
	{
		status_->SetLabel(message);
		status_->Wrap(FromDIP(CONTENT_WIDTH));
		Layout();
	}

	void browse_folder(wxCommandEvent &)
	{
		wxDirDialog chooser(this, "Choose the game data folder", folder_->GetValue(),
							wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
		if (chooser.ShowModal() == wxID_OK) {
			folder_->SetValue(chooser.GetPath());
			set_status("Press Start game to use the selected folder.");
		}
	}

	void start_game(wxCommandEvent &)
	{
		launch_game({});
	}

	void open_multi_replay(wxCommandEvent &)
	{
		const std::vector<wxString> replays =
			launcher_choose_multi_replays(this, folder_->GetValue());
		if (!replays.empty()) {
			launch_game(replays);
		}
	}

	void launch_game(const std::vector<wxString> &replays)
	{
		if (folder_->GetValue().empty()) {
			set_status("Choose a game data folder before starting.");
			return;
		}
		wxFileName directory = wxFileName::DirName(folder_->GetValue());
		if (!directory.MakeAbsolute() || !directory.DirExists()) {
			set_status("The selected game data folder does not exist.");
			return;
		}
		const wxString folder = directory.GetPath();
		const wxString validation = launcher_validate_game_data(folder);
		if (!validation.empty()) {
			set_status(validation);
			return;
		}
		if (!wxFileName::IsFileExecutable(game_)) {
			set_status("The game executable is missing or cannot be launched: " + game_);
			return;
		}
		options_.sound_mode = sound_mode_->GetSelection();
		if (options_.sound_mode == LAUNCHER_SOUND_MT32) {
			if (!refresh_rom_inventory()) {
				set_status("Choose a folder containing a complete MT-32 ROM set before starting.");
				return;
			}
			const legacy_int selected = rom_set_->GetSelection();
			if (selected < 0 || static_cast<size_t>(selected) >= rom_sets_.size()) {
				set_status("Choose which MT-32 ROM set to use before starting.");
				return;
			}
			options_.mt32_model = rom_sets_[selected].id;
			options_.mt32_rom_folder = scanned_rom_folder_;
		} else {
			options_.mt32_rom_folder = rom_folder_->GetValue();
		}
		options_.folder = folder;
		for (legacy_int index = 0; index < LAUNCHER_OPTION_COUNT; ++index) {
			options_.enabled[index] =
				launcher_option_definitions[index].value_for_checked(checks_[index]->GetValue());
		}
		options_.input_method = input_method_->GetSelection();
		options_.hypervision = hypervision_->GetSelection();
		options_.video_mode = video_mode_->GetSelection();
		wxString save_error;
		{
			wxLogNull quiet;
			save_error = launcher_save_options(settings_path_, options_);
		}
		if (!save_error.empty()) {
			set_status(save_error);
			return;
		}
		std::vector<wxString> arguments = launcher_game_arguments(game_, options_);
		wxString manifest;
		if (!replays.empty()) {
			manifest = create_multi_replay_manifest(replays);
			if (manifest.empty()) {
				set_status("Cannot prepare the selected replays for playback.");
				return;
			}
			arguments.push_back(MULTI_REPLAY_MANIFEST_OPTION);
			arguments.push_back(manifest);
		}
		if (!launch_program(arguments, folder, "Cannot start the game executable: " + game_) &&
			!manifest.empty()) {
			wxLogNull quiet;
			wxRemoveFile(manifest);
		}
	}

	void open_track_editor(wxCommandEvent &)
	{
		const wxString error = launcher_open_editor();
		if (!error.empty()) {
			set_status(error);
			return;
		}
		set_status("Track editor opened in your default browser. Choose your game folder there.");
	}

	void start_generator(wxCommandEvent &)
	{
		wxFileName generator(wxStandardPaths::Get().GetExecutablePath());
		generator.SetFullName(GENGHOST_GUI_FILENAME);
		if (!wxFileName::IsFileExecutable(generator.GetFullPath())) {
			set_status("The ghost generator window is missing or cannot be launched: " +
					   generator.GetFullPath());
			return;
		}
		std::vector<wxString> arguments = {generator.GetFullPath()};
		if (!folder_->GetValue().empty()) {
			wxFileName directory = wxFileName::DirName(folder_->GetValue());
			if (!directory.MakeAbsolute()) {
				set_status(
					"Cannot resolve the game data folder. Choose another folder or clear it.");
				return;
			}
			arguments.push_back(DATA_DIRECTORY_OPTION);
			arguments.push_back(directory.GetPath());
		}
		launch_program(arguments, wxEmptyString,
					   "Cannot start the ghost generator window: " + generator.GetFullPath());
	}

	legacy_bool launch_program(const std::vector<wxString> &arguments,
							   const wxString &working_directory, const wxString &failure_message)
	{
		std::vector<const wxChar *> argument_vector;
		for (const wxString &argument : arguments) {
			argument_vector.push_back(argument.c_str());
		}
		argument_vector.push_back(nullptr);
		wxExecuteEnv environment;
		environment.cwd = working_directory;
		legacy_s64 process;
		{
			wxLogNull quiet;
#ifdef __WXQT__
			starting_program_ = true;
#endif
			if (wait_for_game_) {
				Hide();
			}
			process = wxExecute(argument_vector.data(), wait_for_game_ ? wxEXEC_SYNC : wxEXEC_ASYNC,
								nullptr, &environment);
#ifdef __WXQT__
			starting_program_ = false;
#endif
		}
		if (process ==
			(wait_for_game_ ? SYNCHRONOUS_PROCESS_START_FAILURE : PROCESS_START_FAILURE)) {
			Show();
			set_status(failure_message);
			return false;
		}
		if (wait_for_game_) {
			game_exit_code_ = static_cast<legacy_int>(process);
		}
#ifdef __WXQT__
		Close();
#else
		EndModal(wxID_OK);
#endif
		return true;
	}

	wxString game_;
	wxString settings_path_;
	LauncherOptions options_;
	wxTextCtrl *folder_;
	wxChoice *hypervision_;
	wxChoice *video_mode_;
	wxChoice *input_method_;
	wxChoice *sound_mode_;
	wxChoice *rom_set_;
	wxTextCtrl *rom_folder_;
	wxPanel *mt32_fields_;
	wxScrolledWindow *content_;
	wxStaticText *rom_status_;
	wxString scanned_rom_folder_;
	std::vector<LauncherRomSet> rom_sets_;
	wxCheckBox *checks_[LAUNCHER_OPTION_COUNT] = {};
	wxStaticText *status_;
	legacy_bool wait_for_game_;
	legacy_int game_exit_code_ = LAUNCHER_SUCCESS;
#ifdef __WXQT__
	legacy_bool starting_program_ = false;
#endif
};

class LauncherApp : public wxApp
{
	public:
	legacy_bool OnInit() override
	{
		SetAppName(LAUNCHER_APP_NAME);
		SetAppDisplayName(LAUNCHER_TITLE);
		for (legacy_int index = FIRST_ARGUMENT; index < argc; ++index) {
			const wxString argument = argv[index];
			if (argument == TRACK_EDITOR_OPTION) {
				if (track_editor_) {
					return argument_error("Specify " + argument + " only once.");
				}
				track_editor_ = true;
				continue;
			}
			if (argument == WAIT_FOR_GAME_OPTION) {
				if (wait_for_game_) {
					return argument_error("Specify " + argument + " only once.");
				}
				wait_for_game_ = true;
				continue;
			}
			if (argument != GAME_OPTION && argument != DATA_DIRECTORY_OPTION) {
				return argument_error("Unknown launcher option: " + argument);
			}
			if (++index >= argc || wxString(argv[index]).empty()) {
				return argument_error("Missing value for " + argument);
			}
			wxString &value = argument == GAME_OPTION ? game_ : folder_;
			if (!value.empty()) {
				return argument_error("Specify " + argument + " only once.");
			}
			value = argv[index];
		}
		if (track_editor_) {
			if (wait_for_game_ || !game_.empty() || !folder_.empty()) {
				return argument_error("Specify " + wxString(TRACK_EDITOR_OPTION) +
									  " without other launcher options.");
			}
			return true;
		}
		wxFileName game;
		if (game_.empty()) {
			game = wxFileName(wxStandardPaths::Get().GetExecutablePath());
			game.SetFullName(GAME_FILENAME);
		} else {
			game = wxFileName(game_);
		}
		if (!game.MakeAbsolute()) {
			return argument_error("Cannot resolve the game executable: " + game.GetFullPath());
		}
		game_ = game.GetFullPath();
		return true;
	}

	legacy_int OnRun() override
	{
		if (track_editor_) {
			const wxString error = launcher_open_editor();
			if (!error.empty()) {
				std::fprintf(stderr, "%s\n", error.utf8_str().data());
				return LAUNCHER_FAILURE;
			}
			return LAUNCHER_SUCCESS;
		}
		LauncherDialog dialog(game_, folder_, wait_for_game_);
		SetTopWindow(&dialog);
#ifdef __WXQT__
		// wxQt ends modal loops when hiding a dialog. Keep the main window
		// modeless for game waiting and Haiku's native folder panel ordering.
		LauncherPopupFilter popup_filter;
		QApplication::instance()->installEventFilter(&popup_filter);
		dialog.Show();
		wxApp::OnRun();
		QApplication::instance()->removeEventFilter(&popup_filter);
#else
		dialog.ShowModal();
#endif
		SetTopWindow(nullptr);
		return dialog.game_exit_code();
	}

	private:
	legacy_bool argument_error(const wxString &message)
	{
		const wxString usage =
			message + "\n\nUsage: restunts-launcher [--data-dir FOLDER] [--game EXECUTABLE] "
					  "[--wait-for-game]\n       restunts-launcher --track-editor";
		if (track_editor_) {
			std::fprintf(stderr, "%s\n", usage.utf8_str().data());
		} else {
			wxMessageBox(usage, LAUNCHER_TITLE, wxOK | wxICON_ERROR);
		}
		return false;
	}

	wxString game_;
	wxString folder_;
	legacy_bool wait_for_game_ = false;
	legacy_bool track_editor_ = false;
};

wxIMPLEMENT_APP(LauncherApp);
