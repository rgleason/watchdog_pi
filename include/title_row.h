// Title row for windows and dialogs on Android.
//
// Android draws no title bar, so there is nothing to drag and no X to tap.
// The row has the caption, which moves the window when dragged, and an X.
// A dialog with wxRESIZE_BORDER also gets a grip in its bottom right corner:
// in a row of its own, or laid over the corner of the contents.

#ifndef _TITLE_ROW_H_
#define _TITLE_ROW_H_

#ifdef __OCPN__ANDROID__
#define OWN_TITLE_ROW
#endif

#ifdef OWN_TITLE_ROW

#include <functional>
#include <initializer_list>
#include <vector>

#include <wx/wx.h>
#include <wx/scrolwin.h>

// Only QtCore's QEvent: the Qt of the Android builds lacks headers that
// QMouseEvent and QTouchEvent need
#include <QtCore/QEvent>
#include <QtCore/QObject>
#include <QtCore/QPointer>

// What the plugin has added to the Qt part of its windows
inline std::vector<QPointer<QObject>>& QtAdditions()
{
    static std::vector<QPointer<QObject>> additions;
    return additions;
}

// Call this for each of them
inline void ReleaseLater( QObject *object )
{
    std::vector<QPointer<QObject>>& all = QtAdditions();
    for ( size_t i = all.size(); i-- > 0; )
        if ( !all[i] ) all.erase( all.begin() + i );    // deleted with its window
    all.push_back( QPointer<QObject>( object ) );
}

// Call at the end of DeInit(), after the windows were deleted. Android's
// wxWidgets deletes the Qt part of a window only later, when OpenCPN has
// unloaded the plugin already. What the plugin has added to it must be gone by
// then, or OpenCPN crashes.
inline void ReleaseTouch()
{
    for ( const QPointer<QObject>& object : QtAdditions() ) delete object.data();
    QtAdditions().clear();
}

// The part of the screen that windows may use: not under the status bar or
// the navigation bar, as the whole display size would be
inline wxRect UsableScreen()
{
    return ::wxGetClientDisplayRect();
}

// Follows one finger, or the mouse, on a window, in screen coordinates.
//
// This watches Qt's own mouse events, which Qt also makes from touches on
// Android, and takes the place from wxGetMousePosition(). The wx mouse and
// gesture events are not reliable there: a label consumes the drags, and a
// pan gesture is reported in coordinates that move with the window dragged.
class FingerDrag : public QObject
{
public:
    // start: a finger is down; drag: it has moved this far since then.
    FingerDrag( wxWindow *window, std::function<void()> start,
                std::function<void( const wxPoint& )> drag ) :
        QObject( window->GetHandle() ), m_start( start ), m_drag( drag ),
        m_active( false )
    {
        window->GetHandle()->installEventFilter( this );
        ReleaseLater( this );
    }

protected:
    bool eventFilter( QObject *, QEvent *event ) override
    {
        switch ( event->type() ) {
        case QEvent::MouseButtonPress:
            m_active = true;
            m_origin = ::wxGetMousePosition();
            m_start();
            return true;
        case QEvent::MouseMove:
            if ( m_active ) m_drag( ::wxGetMousePosition() - m_origin );
            return true;
        case QEvent::MouseButtonRelease:
            m_active = false;
            return true;
        default:
            return false;
        }
    }

private:
    std::function<void()> m_start;
    std::function<void( const wxPoint& )> m_drag;
    bool m_active;
    wxPoint m_origin;
};

class TitleRow : public wxPanel
{
public:
    // getRect: the window's rectangle on the screen, move: put its top left
    // corner at this point, close: the X was tapped.
    TitleRow( wxWindow *parent, const wxString& caption,
              std::function<wxRect()> getRect,
              std::function<void( const wxPoint& )> move,
              std::function<void()> close ) :
        wxPanel( parent, wxID_ANY ),
        m_getRect( getRect ), m_move( move ), m_close( close )
    {
        const int height = GetRowHeight();
        wxBoxSizer *sizer = new wxBoxSizer( wxHORIZONTAL );
        m_text = new wxStaticText( this, wxID_ANY, caption, wxDefaultPosition,
                                   wxDefaultSize, wxST_NO_AUTORESIZE );
        // A long caption must not make the window wider
        m_text->SetMinSize( wxSize( 4 * GetCharWidth(), height ) );
        sizer->Add( m_text, 1, wxEXPAND | wxLEFT, 5 );
        m_button = new wxButton( this, wxID_ANY, "X", wxDefaultPosition,
                                 wxSize( height, height ) );
        m_button->SetMinSize( wxSize( height, height ) );
        sizer->Add( m_button, 0, wxALIGN_CENTER_VERTICAL, 0 );
        SetSizer( sizer );

        m_button->Connect( wxEVT_COMMAND_BUTTON_CLICKED,
                           wxCommandEventHandler( TitleRow::OnClose ), NULL, this );
        // The caption and the space around it both move the window
        for ( wxWindow *w : { (wxWindow *)m_text, (wxWindow *)this } )
            new FingerDrag( w,
                [this]() { m_startPos = m_getRect().GetPosition(); },
                [this]( const wxPoint& moved ) { DragTo( m_startPos + moved ); } );
    }

    int GetRowHeight() const { return 2 * GetCharHeight(); }

private:
    void DragTo( wxPoint pos )
    {
        const wxRect screen = UsableScreen();
        const wxRect rect = m_getRect();
        // A window wider than the screen can be pulled left to reach the X.
        // The title itself always stays on the screen.
        const int spare = screen.width - rect.width;
        pos.x = wxMax( screen.x + wxMin( 0, spare ), wxMin( pos.x, screen.x + wxMax( 0, spare ) ) );
        pos.y = wxMax( screen.y, wxMin( pos.y, screen.GetBottom() + 1 - GetRowHeight() ) );
        if ( pos != rect.GetPosition() ) m_move( pos );
    }

    void OnClose( wxCommandEvent& WXUNUSED( event ) ) { m_close(); }

    std::function<wxRect()> m_getRect;
    std::function<void( const wxPoint& )> m_move;
    std::function<void()> m_close;
    wxPoint m_startPos;
    wxStaticText *m_text;
    wxButton *m_button;
};

// Drag it to resize the window, as with the corner of a desktop window
class ResizeGrip : public wxPanel
{
public:
    // side: in text heights
    ResizeGrip( wxTopLevelWindow *window, double side = 2 ) :
        wxPanel( window, wxID_ANY ), m_window( window )
    {
        const int pixels = (int)( side * GetCharHeight() );
        SetMinSize( wxSize( pixels, pixels ) );
        SetSize( wxSize( pixels, pixels ) );
        Connect( wxEVT_PAINT, wxPaintEventHandler( ResizeGrip::OnPaint ), NULL, this );
        new FingerDrag( this,
            [this]() { m_startSize = m_window->GetSize(); },
            [this]( const wxPoint& moved ) { ResizeBy( moved ); } );
    }

private:
    void ResizeBy( const wxPoint& moved )
    {
        const wxRect screen = UsableScreen();
        const wxPoint pos = m_window->GetPosition();
        // Not smaller than the title row and a few lines, not past the screen
        wxSize size = m_startSize + wxSize( moved.x, moved.y );
        size.IncTo( wxSize( 20 * GetCharWidth(), 8 * GetCharHeight() ) );
        size.DecTo( wxSize( screen.GetRight() + 1 - wxMax( screen.x, pos.x ),
                            screen.GetBottom() + 1 - wxMax( screen.y, pos.y ) ) );
        if ( size == m_window->GetSize() ) return;
        m_window->SetSize( size );
        m_window->Layout();
    }

    // Three diagonal lines, as on a desktop window's corner
    void OnPaint( wxPaintEvent& WXUNUSED( event ) )
    {
        wxPaintDC dc( this );
        const wxSize size = GetClientSize();
        const int step = wxMax( 3, size.x / 5 );
        dc.SetPen( wxPen( GetForegroundColour(), wxMax( 1, step / 3 ) ) );
        for ( int i = 1; i <= 3; i++ )
            dc.DrawLine( size.x - i * step, size.y - 1, size.x - 1, size.y - i * step );
    }

    wxTopLevelWindow *m_window;
    wxSize m_startSize;
};

// Gives the dialog this size, or as much of it as fits, centred on the screen
inline void FitDialogToScreen( wxDialog *dialog, wxSize size )
{
    const wxRect screen = UsableScreen();
    size.DecTo( wxSize( screen.width - 2 * dialog->GetCharWidth(),
                        screen.height - 2 * dialog->GetCharHeight() ) );
    dialog->SetSize( size );
    dialog->Layout();
    dialog->Move( wxPoint( screen.x + ( screen.width - size.x ) / 2,
                           screen.y + ( screen.height - size.y ) / 2 ) );
}

// Puts the window at this place and size, or as near as fits on the screen
inline void PlaceOnScreen( wxWindow *window, wxRect rect )
{
    const wxRect screen = UsableScreen();
    rect.width = wxMin( rect.width, screen.width );
    rect.height = wxMin( rect.height, screen.height );
    rect.x = wxMax( screen.x, wxMin( rect.x, screen.GetRight() + 1 - rect.width ) );
    rect.y = wxMax( screen.y, wxMin( rect.y, screen.GetBottom() + 1 - rect.height ) );
    window->SetSize( rect );
    window->Layout();
}

// Call at the end of a dialog's constructor: adds the title row, and keeps
// the dialog within the screen so that OK and Cancel can be reached.
// wanted: size to use if there is room, for contents that scroll.
// gripOver: the resize grip lies over the bottom right corner of the
// contents, taking no height of its own. Not for a dialog with buttons there.
// The X cancels a modal dialog; any other gets a close event, as on a desktop.
inline void AddDialogTitleRow( wxDialog *dialog, const wxSize& wanted = wxDefaultSize,
                               bool gripOver = false )
{
    // The dialog's own pan gesture would take the drags on the title row
    dialog->GetHandle()->ungrabGesture( Qt::PanGesture );

    TitleRow *row = new TitleRow( dialog, dialog->GetTitle(),
        [dialog]() { return dialog->GetRect(); },
        [dialog]( const wxPoint& pos ) { dialog->Move( pos ); },
        [dialog]() {
            if ( dialog->IsModal() ) dialog->EndModal( wxID_CANCEL );
            else dialog->Close();
        } );
    // Around the dialog's own sizer, which may be a grid with growable rows
    wxBoxSizer *outer = new wxBoxSizer( wxVERTICAL );
    outer->Add( row, 0, wxEXPAND, 0 );
    outer->Add( dialog->GetSizer(), 1, wxEXPAND, 0 );
    if ( dialog->HasFlag( wxRESIZE_BORDER ) ) {
        if ( gripOver ) {
            // Outside the sizer, made after the contents so that it is above them
            ResizeGrip *grip = new ResizeGrip( dialog, 1.5 );
            dialog->Bind( wxEVT_SIZE, [dialog, grip]( wxSizeEvent& event ) {
                const wxSize area = dialog->GetClientSize();
                const wxSize side = grip->GetSize();
                grip->Move( area.x - side.x, area.y - side.y );
                grip->Raise();
                event.Skip();
            } );
        } else
            outer->Add( new ResizeGrip( dialog ), 0, wxALIGN_RIGHT, 0 );
    }
    dialog->SetSizer( outer, false );
    dialog->SetMinSize( wxDefaultSize );
    dialog->Fit();

    wxSize size = dialog->GetSize();
    size.IncTo( wanted );
    FitDialogToScreen( dialog, size );
}

// A preferences page that scrolls when it does not fit on the screen
inline wxPanel *NewScrolledPage( wxWindow *parent )
{
    wxScrolledWindow *page = new wxScrolledWindow( parent, wxID_ANY, wxDefaultPosition,
        wxDefaultSize, wxTAB_TRAVERSAL | wxHSCROLL | wxVSCROLL );
    page->SetScrollRate( 1, 1 );
    return page;
}

// For a dialog whose contents are on a NewScrolledPage: they scroll if the
// screen is too small, the buttons (if any) stay visible below them.
inline void AddDialogPage( wxDialog *dialog, wxWindow *page, wxSizer *buttons = NULL )
{
    wxBoxSizer *sizer = new wxBoxSizer( wxVERTICAL );
    sizer->Add( page, 1, wxEXPAND, 0 );
    wxSize wanted = page->GetSizer()->GetMinSize()
        + wxSize( 4 * dialog->GetCharWidth(), 4 * dialog->GetCharHeight() );
    if ( buttons ) {
        sizer->Add( buttons, 0, wxALIGN_RIGHT | wxALL, 5 );
        wanted.y += buttons->GetMinSize().y + 10;
    }
    dialog->SetSizer( sizer );
    AddDialogTitleRow( dialog, wanted );
}

#endif  // OWN_TITLE_ROW

#endif  // _TITLE_ROW_H_
