/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  watchdog Plugin
 * Author:   Sean D'Epagnier
 *
 ***************************************************************************
 *   Copyright (C) 2018 by Sean D'Epagnier                                 *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301,  USA.         *
 ***************************************************************************
 */

#include <wx/imaglist.h>
#include <wx/filename.h>

#include "watchdog_pi.h"
#include "WatchdogDialog.h"
#include "NewAlarmDialog.h"
#include "EditAlarmDialog.h"
#include "title_row.h"
#include "keep_on_screen.h"

#ifdef __OCPN__ANDROID__
#include "qdebug.h"
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QAbstractScrollArea>
#include <QtWidgets/QStyledItemDelegate>
#endif

/* XPM */
const char * box_xpm[] = {
"20 20 3 1",
" 	c None",
".	c #FFFFFF",
"+	c #333333",
"....................",
".++++++++++++++++++.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".++++++++++++++++++.",
"...................."};

/* XPM */
const char * check_xpm[] = {
"20 20 3 1",
" 	c None",
".	c #FFFFFF",
"+	c #333333",
"....................",
".++++++++++++++++++.",
".+................+.",
".+.++..........++.+.",
".+.+++........+++.+.",
".+..+++......+++..+.",
".+...+++....+++...+.",
".+....+++..+++....+.",
".+.....++++++.....+.",
".+......++++......+.",
".+......++++......+.",
".+.....++++++.....+.",
".+....+++..+++....+.",
".+...+++....+++...+.",
".+..+++......+++..+.",
".+.+++........+++.+.",
".+.++..........++.+.",
".+................+.",
".++++++++++++++++++.",
"...................."};


enum AlarmStatus { ALARM_ENABLED, ALARM_TYPE, ALARM_STATUS, ALARM_COUNT };

#ifdef __OCPN__ANDROID__
// Draws each row of the alarm list in its alarm's colour: red when it has
// gone off, blue for a special one. Qt is told the colour directly, as the
// colour wxWidgets sets may be lost to the style, and is dropped while the
// row is selected. Takes the place of wxWidgets' own delegate, which only
// edits the text in place, and this list's text is not edited.
class AlarmColourDelegate : public QStyledItemDelegate
{
public:
    AlarmColourDelegate(QObject *parent) : QStyledItemDelegate(parent)
    {
        ReleaseLater(this);
    }

protected:
    void initStyleOption(QStyleOptionViewItem *option,
                         const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        const int row = index.row();
        if (row < 0 || row >= (int)Alarm::s_Alarms.size())
            return;      // the "right click to add alarms" row
        const Alarm *alarm = Alarm::s_Alarms[row];
        QColor colour;
        if (alarm->m_bSpecial)
            colour = QColor(0, 0, 255);
        else if (alarm->m_bFired)
            colour = QColor(255, 0, 0);
        else
            return;
        option->palette.setColor(QPalette::Text, colour);
        option->palette.setColor(QPalette::HighlightedText, colour);
    }
};
#endif

WatchdogDialog::WatchdogDialog( watchdog_pi &_watchdog_pi, wxWindow* parent)
    : WatchdogDialogBase( parent ), m_watchdog_pi(_watchdog_pi)
{
    Connect(wxEVT_CLOSE_WINDOW, wxCloseEventHandler(WatchdogDialog::OnClose), NULL, this);

    //wxFont *dFont = GetOCPNScaledFont_PlugIn(_("Dialog"));
    //SetFont(*dFont);

    wxFileConfig *pConf = GetOCPNConfigObject();

    pConf->SetPath ( _T( "/Settings/Watchdog" ) );

    wxSize size;
#ifndef __OCPN__ANDROID__
#ifdef __WXGTK__
    Move(0, 0);        // workaround for gtk autocentre dialog behavior
#endif
    Move(pConf->Read ( _T ( "DialogPosX" ), 20L ), pConf->Read ( _T ( "DialogPosY" ), 20L ));
    pConf->Read ( _T ( "DialogWidth" ), &size.x, GetSize().x);
    pConf->Read ( _T ( "DialogHeight" ), &size.y, GetSize().y);
#else
    wxRect tbRect = GetMasterToolbarRect();
    wxPoint pNew;
    pNew.x = tbRect.x + tbRect.width + 4;
    pNew.y = tbRect.x + tbRect.width + 4;  // Reasonable spot
    int widthAvail =
        GetCanvasByIndex(0)->GetClientSize().x - pNew.x;

    Move( pNew);
    // Not the whole width, so that it can be moved sideways as well
    size.x = wxMin(widthAvail, 60 * GetCharWidth());
    size.y = 5 * GetCharHeight();   //Allow a few lines.
#endif

    m_lStatus->InsertColumn(ALARM_ENABLED, "X");
    m_lStatus->InsertColumn(ALARM_TYPE, "T");
    m_lStatus->InsertColumn(ALARM_STATUS, "S");
    m_lStatus->InsertColumn(ALARM_COUNT, "C");

#ifndef __OCPN__ANDROID__
    m_lStatus->SetColumnWidth(ALARM_ENABLED, wxLIST_AUTOSIZE);
    m_lStatus->SetColumnWidth(ALARM_TYPE, wxLIST_AUTOSIZE);
    m_lStatus->SetColumnWidth(ALARM_STATUS, wxLIST_AUTOSIZE);
    m_lStatus->SetColumnWidth(ALARM_COUNT, wxLIST_AUTOSIZE);
#else
    // No horizontal scroll bar: the window is made wider instead, and a
    // status too long for it ends in "..."
    if (QAbstractScrollArea *area = qobject_cast<QAbstractScrollArea *>(m_lStatus->GetHandle()))
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Alarms that have gone off in red, drawn by Qt itself
    if (QAbstractItemView *view = qobject_cast<QAbstractItemView *>(m_lStatus->GetHandle()))
        view->setItemDelegate(new AlarmColourDelegate(view));
#endif

    // The list's text: OpenCPN's dialog font, which follows the display
    // scale and OpenCPN's font settings, at the size chosen in Configuration
    long textSize;
    if (!pConf->Read(_T("TextSize"), &textSize)) {
        textSize = 100;
        // Before there was a size there was a font picker: keep its size
        wxString saved;
        if (pConf->Read(_T("Font"), &saved)) {
            wxFont font(saved);
            const int base = GetOCPNScaledFont_PlugIn(_("Dialog"))->GetPointSize();
            if (font.IsOk() && base > 0)
                textSize = font.GetPointSize() * 100 / base;
        }
    }
    m_textSize = -1;
    SetTextSize(textSize);

#ifndef __OCPN__ANDROID__
    this->GetSizer()->Fit( this );
    this->Layout();
    // Smallest useful size, in characters so that it follows the display scale
    this->SetSizeHints( 25 * GetCharWidth(), 6 * GetCharHeight() );
    SetSize(size);
    // The saved place may be off the screen now: a monitor gone, the scale changed
    KeepOnScreen(this);
#else
    SetSize(size);
#endif

#ifdef OWN_TITLE_ROW
    const wxPoint place = GetPosition();
    // Room for the title row as well. The resize grip lies over the
    // corner of the list, so that it takes no row of its own.
    AddDialogTitleRow(this, wxSize(size.x, size.y + 2 * GetCharHeight()), true);
    // Where it was moved and resized to last time, if it still fits
    long x, y, w, h;
    if (pConf->Read(_T("DialogPosX"), &x) && pConf->Read(_T("DialogPosY"), &y) &&
        pConf->Read(_T("DialogWidth"), &w) && pConf->Read(_T("DialogHeight"), &h))
        PlaceOnScreen(this, wxRect(x, y, wxMax(w, 20L * GetCharWidth()),
                                   wxMax(h, 8L * GetCharHeight())));
    else
        Move(place);
#endif
}

// percent: of OpenCPN's dialog font
void WatchdogDialog::SetTextSize(int percent)
{
    percent = wxMax((int)MIN_TEXT_SIZE, wxMin((int)MAX_TEXT_SIZE, percent));
    if (percent == m_textSize)
        return;
    m_textSize = percent;

    wxFont font = *GetOCPNScaledFont_PlugIn(_("Dialog"));
    font.SetPointSize(wxMax(1, (font.GetPointSize() * percent + 50) / 100));
    m_lStatus->SetFont(font);

    // Check boxes as tall as the text, whatever the display scale. The box
    // fills its picture, so the rows are no taller than the text makes them.
    int imageRefSize = m_lStatus->GetCharHeight();
    wxImageList *imglist = new wxImageList(imageRefSize, imageRefSize, true, 1);

    wxFileName fn;
    fn.SetPath(GetPluginDataDir("watchdog_pi"));
    fn.AppendDir(_T("data"));

    const char **xpms[] = { box_xpm, check_xpm };
    const wxString svgs[] = { _T("checkbox_clear.svg"), _T("checkbox_set.svg") };
    for (int i = 0; i < 2; i++) {
        fn.SetFullName(svgs[i]);
        wxBitmap bm = GetBitmapFromSVGFile(fn.GetFullPath(), imageRefSize, imageRefSize);
        if (!bm.IsOk()) {   // data folder missing: scale the built in picture
            wxImage img = wxBitmap(xpms[i]).ConvertToImage();
            bm = wxBitmap(img.Rescale(imageRefSize, imageRefSize, wxIMAGE_QUALITY_HIGH));
        }
        imglist->Add(bm);
    }

    m_lStatus->AssignImageList(imglist, wxIMAGE_LIST_SMALL);
#ifdef __OCPN__ANDROID__
    m_lStatus->GetHandle()->setIconSize(QSize(imageRefSize, imageRefSize));
    // Wider than the box, to be easy to tap
    m_lStatus->SetColumnWidth(ALARM_ENABLED, imageRefSize * 3 / 2 + m_lStatus->GetCharWidth());
    m_lStatus->SetColumnWidth(ALARM_TYPE, m_lStatus->GetCharWidth() * 10);
    m_lStatus->SetColumnWidth(ALARM_STATUS, m_lStatus->GetCharWidth() * 10);
    m_lStatus->SetColumnWidth(ALARM_COUNT, m_lStatus->GetCharWidth() * 3);
#endif

    // Columns to the new text, if the list is filled already
    if (m_lStatus->GetItemCount() > 0)
        UpdateAlarms();
    m_lStatus->Refresh();
    Layout();

    wxFileConfig *pConf = GetOCPNConfigObject();
    pConf->SetPath ( _T( "/Settings/Watchdog" ) );
    pConf->Write ( _T ( "TextSize" ), m_textSize );
}

// The X, on the title bar or the Android title row, hides the window and
// lets the toolbar button pop back up
void WatchdogDialog::OnClose( wxCloseEvent& event )
{
    Hide();
    m_watchdog_pi.SetToolbarState(false);
}

WatchdogDialog::~WatchdogDialog()
{
    Alarm::StopAll();

    wxFileConfig *pConf = GetOCPNConfigObject();
    pConf->SetPath ( _T ( "/Settings/Watchdog" ) );

    pConf->Write ( _T ( "DialogPosX" ), GetPosition().x );
    pConf->Write ( _T ( "DialogPosY" ), GetPosition().y );
    pConf->Write ( _T ( "DialogWidth" ), GetSize().x);
    pConf->Write ( _T ( "DialogHeight" ), GetSize().y);

    m_watchdog_pi.m_WatchdogDialog = NULL;
}

void WatchdogDialog::UpdateAlarms()
{
    while((int)Alarm::s_Alarms.size() > m_lStatus->GetItemCount()) {
        wxListItem item;
        m_lStatus->InsertItem(0, item);
    }

    while(m_lStatus->GetItemCount() > (int)Alarm::s_Alarms.size())
        m_lStatus->DeleteItem(0);

    for(unsigned int i=0; i<Alarm::s_Alarms.size(); i++)
        UpdateStatus(i);

    if(Alarm::s_Alarms.size() == 0) {
        wxListItem item;
        m_lStatus->InsertItem(0, item);
        m_lStatus->SetItem(0, ALARM_TYPE, _("right click to add alarms"));
        m_lStatus->SetColumnWidth(ALARM_TYPE, wxLIST_AUTOSIZE);
    }
}

void WatchdogDialog::UpdateStatus(int index)
{
    Alarm *alarm = Alarm::s_Alarms[index];
    m_lStatus->SetItemImage(index, alarm->m_bEnabled ? 1 : 0);

//    m_lAlarms->SetItem(index, ALARM_ENABLED, alarm->m_bEnabled ? _T("X") : _T(""));
    m_lStatus->SetColumnWidth(ALARM_ENABLED, wxLIST_AUTOSIZE);
    m_lStatus->SetItem(index, ALARM_TYPE, alarm->Type());
    m_lStatus->SetColumnWidth(ALARM_TYPE, wxLIST_AUTOSIZE);
    m_lStatus->SetItem(index, ALARM_STATUS, alarm->GetStatus());
    m_lStatus->SetItem(index, ALARM_COUNT, wxString::Format("%d", alarm->GetCount()));
    if(alarm->m_bSpecial)
        m_lStatus->SetItemTextColour(index, *wxBLUE);
    else
        m_lStatus->SetItemTextColour(index, alarm->m_bFired ? *wxRED: *wxBLACK);
    m_lStatus->SetColumnWidth(ALARM_STATUS, wxLIST_AUTOSIZE);
    m_lStatus->SetColumnWidth(ALARM_COUNT, wxLIST_AUTOSIZE);
}

void WatchdogDialog::OnLeftDown( wxMouseEvent& event )
{
    if(event.GetX() >= m_lStatus->GetColumnWidth(0))
        return;

    wxPoint pos = event.GetPosition();
    int flags = 0;
    long index = HitTest(pos, flags);
    if(index < 0)
        return;

    Alarm *alarm = Alarm::s_Alarms[index];
    alarm->m_bEnabled = !alarm->m_bEnabled;
    if(!alarm->m_bEnabled) {
        alarm->m_bFired = false;
        RequestRefresh(GetOCPNCanvasWindow());
    }
    UpdateStatus(index);
}

void WatchdogDialog::OnRightDown( wxMouseEvent& event )
{
    wxPoint pos = event.GetPosition();
#ifdef __OCPN__ANDROID__
    pos.y -= GetPosition().y + m_lStatus->GetPosition().y;  // list is below the title row
//    qDebug() << pos.y << pos.x;
#endif

    int flags = 0;

    long index = HitTest(pos, flags);

    if(index >= 0)
        m_menualarm = Alarm::s_Alarms[index];

    m_Edit->Enable(index >= 0);
    m_Reset->Enable(index >= 0);
    m_Delete->Enable(index >= 0);
    
    WatchdogDialogBaseOnContextMenu(event);
}

void WatchdogDialog::OnDoubleClick( wxMouseEvent& event )
{
    if(event.GetX() < m_lStatus->GetColumnWidth(0))
        return;

    wxPoint pos = event.GetPosition();
    int flags = 0;
    long index = HitTest(pos, flags);
    if(index < 0) {
        // double click but not on alarm, add a new one
        wxCommandEvent e;
        OnNew(e);
        return;
    }

    Alarm *alarm = Alarm::s_Alarms[index];
    EditAlarmDialog dlg(this, alarm);
    if(dlg.ShowModal() == wxID_OK)
        dlg.Save();
}

void WatchdogDialog::OnNew( wxCommandEvent& event )
{
    NewAlarmDialog dlg(this);
    if(dlg.ShowModal() == wxID_CANCEL)
        return;


    int type = dlg.GetSelectedAlarmType();
    if(type < 0)
        return;

    Alarm *alarm = Alarm::NewAlarm((AlarmType)type);
    if(!alarm) return;

    EditAlarmDialog edlg(this, alarm);
    if(edlg.ShowModal() == wxID_OK) {
        edlg.Save();
        Alarm::s_Alarms.push_back(alarm);
        UpdateAlarms();
    } else
        delete alarm;
}

void WatchdogDialog::OnEdit( wxCommandEvent& event )
{
    EditAlarmDialog dlg(this, m_menualarm);
    if(dlg.ShowModal() == wxID_OK)
        dlg.Save();
    UpdateAlarms();
}

void WatchdogDialog::OnReset( wxCommandEvent& event )
{
    m_menualarm->Reset();
    UpdateAlarms();
}

void WatchdogDialog::OnDelete( wxCommandEvent& event )
{
    std::vector<Alarm*>::iterator it = Alarm::s_Alarms.begin();
    while(*it != m_menualarm)
        it++;
    Alarm::s_Alarms.erase(it);
    delete m_menualarm;
    UpdateAlarms();
}

void WatchdogDialog::OnResetAll( wxCommandEvent& event )
{
    Alarm::ResetAll();
    UpdateAlarms();
}

void WatchdogDialog::OnDeleteAll( wxCommandEvent& event )
{
    Alarm::DeleteAll();
    UpdateAlarms();
}

void WatchdogDialog::OnConfiguration( wxCommandEvent& event )
{
    m_watchdog_pi.ShowConfigurationDialog( this );
}

long WatchdogDialog::HitTest(wxPoint pos, int flags)
{
    if(Alarm::s_Alarms.size() == 0)
        return -1;

    return m_lStatus->HitTest(pos, flags);
}
