#ifndef RESTUNTS_LAUNCHER_EDITOR_EXPORT_H
#define RESTUNTS_LAUNCHER_EDITOR_EXPORT_H

#include <wx/filename.h>
#include <wx/string.h>

/* Materialize the self-contained editor under the RecompLauncher data cache
 * when managed, or the browser-visible Downloads folder otherwise.
 * Empty means success; exported is unchanged on failure. */
wxString launcher_export_editor(const wxFileName &source, const wxString &downloads,
								wxFileName &exported);

#endif
