// Keeps a window where it can be moved and closed.
//
// A window restored to a saved position can end up off the screen, when a
// monitor is gone or the display scale has changed, and a window that was
// fitted to its contents can be taller than a small or scaled screen. Either
// way its title bar, and the close box on it, can no longer be reached.

#ifndef _KEEP_ON_SCREEN_H_
#define _KEEP_ON_SCREEN_H_

// Android has its own title row instead: see title_row.h
#ifndef __OCPN__ANDROID__

#include <wx/wx.h>
#include <wx/display.h>

// Shrink the window to the work area of the display it is on (the main
// display if it is on none), then move it so that all of it is on that area.
inline void KeepOnScreen( wxWindow *window )
{
    int index = wxDisplay::GetFromWindow( window );
    if ( index == wxNOT_FOUND ) index = 0;
    const wxRect area = wxDisplay( (unsigned)index ).GetClientArea();
    if ( area.IsEmpty() ) return;

    wxRect rect = window->GetRect();
    rect.width = wxMin( rect.width, area.width );
    rect.height = wxMin( rect.height, area.height );
    rect.x = wxMax( area.x, wxMin( rect.x, area.GetRight() + 1 - rect.width ) );
    rect.y = wxMax( area.y, wxMin( rect.y, area.GetBottom() + 1 - rect.height ) );
    if ( rect != window->GetRect() ) window->SetSize( rect );
}

#endif  // __OCPN__ANDROID__

#endif  // _KEEP_ON_SCREEN_H_
