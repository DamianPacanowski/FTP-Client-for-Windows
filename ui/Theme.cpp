#include "Theme.h"
#include "../core/Settings.h"
#include <objidl.h>
#include <gdiplus.h>
#include <oleacc.h> // Scrollbar accessibility state constants only; no extra library.

namespace Theme {
namespace {
using namespace Gdiplus;
Style current = Style::Metal;
ULONG_PTR gdipToken = 0;
HBRUSH darkBrush = NULL, inputBrush = NULL;
HFONT versionFont = NULL, consoleFont = NULL;
HICON logo = NULL;
constexpr int LogoSize = 34, LogoX = 16, LogoY = 9;
// Keep the existing system-menu hit area independent of the icon artwork.
constexpr int LogoHitSize = 37, LogoHitY = 7;
constexpr UINT_PTR paintSubclass = 0x54484D31;
constexpr UINT_PTR dialogSubclass = 0x54484D32;
constexpr COLORREF dark = RGB(17,19,22), field = RGB(12,14,17), silver = RGB(220,227,233);
struct ListColors { HWND window = NULL; COLORREF background=0, text=0, textBackground=0; DWORD extended=0; int fittedWidth=-1; bool fitting=false; };
ListColors original[2];
HFONT logFont = NULL;
HDC backdropDC = NULL;
HBITMAP backdropBitmap = NULL;
HGDIOBJ backdropOld = NULL;
SIZE backdropSize = {};
void ReleaseBackdrop() {
    if(backdropDC && backdropOld && backdropOld!=HGDI_ERROR) SelectObject(backdropDC,backdropOld);
    if(backdropBitmap) DeleteObject(backdropBitmap);
    if(backdropDC) DeleteDC(backdropDC);
    backdropDC=NULL; backdropBitmap=NULL; backdropOld=NULL; backdropSize={};
}

void Rounded(GraphicsPath& path, const RectF& r, REAL radius) {
    REAL d = (std::min)(radius*2.0f, (std::min)(r.Width, r.Height));
    if (d <= 0) return;
    path.AddArc(r.X,r.Y,d,d,180,90);
    path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
    path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
    path.CloseFigure();
}
void MetalShape(Graphics& g, RectF r, REAL radius, bool pressed=false, bool disabled=false) {
    if (r.Width < 2 || r.Height < 2) return;
    GraphicsPath path; Rounded(path,r,radius);
    Color c[] = {Color(255,235,240,244),Color(255,146,153,161),Color(255,155,164,173),Color(255,214,222,229),Color(255,121,130,139)};
    if (pressed) { c[0]=Color(255,98,107,115); c[1]=Color(255,110,118,126); c[2]=Color(255,150,159,168); c[3]=Color(255,174,184,193); }
    if (disabled) { for (auto& v:c) v=Color(255,91,96,103); }
    REAL p[]={0.f,.14f,.47f,.52f,1.f};
    LinearGradientBrush fill(r,c[0],c[4],LinearGradientModeVertical);
    fill.SetInterpolationColors(c,p,5); g.FillPath(&fill,&path);
    Pen edge(Color(255,215,223,230),1.0f); g.DrawPath(&edge,&path);
}
void Frame(Graphics& g, RECT r) {
    if (r.right-r.left < 12 || r.bottom-r.top < 12) return;
    RectF rect(REAL(r.left),REAL(r.top),REAL(r.right-r.left),REAL(r.bottom-r.top));
    GraphicsPath shadow; Rounded(shadow,RectF(rect.X+1,rect.Y+2,rect.Width,rect.Height),9);
    SolidBrush black(Color(150,0,0,0)); g.FillPath(&black,&shadow);
    MetalShape(g,rect,8);
    RectF inner(rect.X+4,rect.Y+4,rect.Width-8,rect.Height-8);
    GraphicsPath in; Rounded(in,inner,5); SolidBrush body(Color(255,17,19,22)); g.FillPath(&body,&in);
    Pen lip(Color(255,55,63,70),1); g.DrawPath(&lip,&in);
}
RECT ChildRect(HWND parent, HWND child) {
    RECT r={}; if (child && GetWindowRect(child,&r)) MapWindowPoints(NULL,parent,reinterpret_cast<POINT*>(&r),2); return r;
}
Text Caption(HWND hwnd) {
    int n=GetWindowTextLength(hwnd); if(n<=0) return {};
    std::vector<TCHAR> s(static_cast<size_t>(n)+1); GetWindowText(hwnd,s.data(),n+1); return Text(s.data());
}
void Label(HDC dc, HWND hwnd, RECT r, const Text& s, COLORREF color, UINT flags) {
    int saved=SaveDC(dc); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,color);
    HFONT font=reinterpret_cast<HFONT>(SendMessage(hwnd,WM_GETFONT,0,0));
    if(font) SelectObject(dc,font);
    DrawText(dc,s.c_str(),-1,&r,flags); if(saved) RestoreDC(dc,saved);
}
// All click, keyboard, capture, focus, default-button and checkbox behavior stays native.
// This subclass handles drawing only. Native restores the original window procedure painting.
void PaintButton(HWND hwnd,HDC dc) {
    RECT r={}; GetClientRect(hwnd,&r); FillRect(dc,&r,darkBrush);
    const DWORD style=static_cast<DWORD>(GetWindowLongPtr(hwnd,GWL_STYLE));
    const bool check=(style & BS_TYPEMASK)==BS_AUTOCHECKBOX || (style & BS_TYPEMASK)==BS_CHECKBOX;
    const bool enabled=IsWindowEnabled(hwnd)!=FALSE;
    const LRESULT state=SendMessage(hwnd,BM_GETSTATE,0,0);
    {
        Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
        if(check) {
            RectF box(2.f,REAL((r.bottom-17)/2),17.f,17.f); MetalShape(g,box,3,false,!enabled);
            SolidBrush interior(Color(255,15,20,24)); g.FillRectangle(&interior,box.X+3,box.Y+3,11.f,11.f);
            if(SendMessage(hwnd,BM_GETCHECK,0,0)==BST_CHECKED) {
                Pen tick(Color(255,74,218,237),2.3f); PointF points[]={PointF(box.X+4,box.Y+8),PointF(box.X+7,box.Y+12),PointF(box.X+14,box.Y+4)}; g.DrawLines(&tick,points,3);
            }
        } else {
            MetalShape(g,RectF(1,1,REAL(r.right-2),REAL(r.bottom-2)),6,(state&BST_PUSHED)!=0,!enabled);
            if(enabled) { Pen rim(Color(180,77,210,226),1); g.DrawLine(&rim,6.f,REAL(r.bottom-3),REAL(r.right-6),REAL(r.bottom-3)); }
        }
    }
    RECT text=r; if(check) text.left+=24; else {text.left+=4;text.right-=4;}
    Label(dc,hwnd,text,Caption(hwnd),enabled?(check?silver:RGB(10,15,20)):RGB(183,188,193),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|(check?DT_LEFT:DT_CENTER));
    if(GetFocus()==hwnd && !(SendMessage(hwnd,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)) { RECT focus=text; InflateRect(&focus,-3,-3); DrawFocusRect(dc,&focus); }
}
void PaintCombo(HWND hwnd,HDC dc) {
    RECT r={}; GetClientRect(hwnd,&r); FillRect(dc,&r,darkBrush);
    const bool enabled=IsWindowEnabled(hwnd)!=FALSE;
    int arrow=(std::min)(25,(std::max)(16,GetSystemMetrics(SM_CXVSCROLL)+5));
    {
        Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
        MetalShape(g,RectF(1,1,REAL(r.right-2),REAL(r.bottom-2)),5,false,!enabled);
        SolidBrush b(Color(255,12,14,17)); g.FillRectangle(&b,4.f,4.f,REAL((std::max)(0L,r.right-arrow-5)),REAL((std::max)(0L,r.bottom-8)));
        SolidBrush a(Color(255,15,20,25)); REAL cx=REAL(r.right-arrow/2),cy=REAL(r.bottom/2); PointF tri[]={PointF(cx-4,cy-2),PointF(cx+4,cy-2),PointF(cx,cy+3)}; g.FillPolygon(&a,tri,3);
    }
    RECT t=r;t.left+=8;t.right-=arrow+3;
    Text value; LRESULT i=SendMessage(hwnd,CB_GETCURSEL,0,0);
    if(i!=CB_ERR) { LRESULT n=SendMessage(hwnd,CB_GETLBTEXTLEN,i,0); if(n>=0 && n<65536) { std::vector<TCHAR> s(static_cast<size_t>(n)+1); SendMessage(hwnd,CB_GETLBTEXT,i,reinterpret_cast<LPARAM>(s.data())); value=s.data(); } }
    Label(dc,hwnd,t,value,enabled?silver:RGB(140,145,150),DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(GetFocus()==hwnd) { InflateRect(&t,-2,-3); DrawFocusRect(dc,&t); }
}
void PaintHeader(HWND hwnd,HDC dc) {
    RECT r={}; GetClientRect(hwnd,&r); FillRect(dc,&r,darkBrush);
    const int count=Header_GetItemCount(hwnd);
    for(int i=0;i<count;++i) {
        RECT item={}; if(!Header_GetItemRect(hwnd,i,&item)) continue;
        if(item.right<=0 || item.left>=r.right) continue;
        TCHAR s[512]={}; HDITEM hd={}; hd.mask=HDI_TEXT|HDI_FORMAT; hd.pszText=s; hd.cchTextMax=512;
        if(!Header_GetItem(hwnd,i,&hd)) continue;
        { Graphics g(dc); RectF bounds(REAL(item.left),0,REAL(item.right-item.left),REAL(r.bottom-1));
          MetalShape(g,bounds,2); SolidBrush shade(Color(65,0,0,0)); g.FillRectangle(&shade,bounds); }
        RECT t=item;t.left+=5;t.right-=5;
        UINT align=(hd.fmt&HDF_CENTER)?DT_CENTER:(hd.fmt&HDF_RIGHT)?DT_RIGHT:DT_LEFT;
        Label(dc,hwnd,t,Text(s),RGB(12,17,22),DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|align);
    }
}
// Draw a skin for the existing non-client scrollbars. Windows still owns their
// dimensions, range, thumb tracking, mouse capture and keyboard/wheel input.
constexpr UINT_PTR scrollbarSubclass = 0x54484D33;
struct ScrollParts { RECT before{}, thumb{}, after{}; bool hasThumb=false; };
ScrollParts ScrollGeometry(RECT bar, bool vertical, int button, int top, int bottom, bool visibleThumb) {
    ScrollParts p{};
    const int length=static_cast<int>(vertical?bar.bottom-bar.top:bar.right-bar.left);
    if(length<=0) return p;
    button=(std::max)(0,(std::min)(button,length/2));
    auto segment=[&](int a,int b){ RECT r=bar; if(vertical){r.top+=a;r.bottom=bar.top+b;}else{r.left+=a;r.right=bar.left+b;}return r; };
    p.before=segment(0,button);p.after=segment(length-button,length);
    top=(std::max)(button,(std::min)(top,length-button));
    bottom=(std::max)(top,(std::min)(bottom,length-button));
    p.hasThumb=visibleThumb && bottom>top;
    if(p.hasThumb) p.thumb=segment(top,bottom);
    return p;
}
void ScrollPiece(Graphics& g, RECT r, DWORD state, bool thumb) {
    const bool disabled=(state&STATE_SYSTEM_UNAVAILABLE)!=0;
    const bool pressed=(state&STATE_SYSTEM_PRESSED)!=0;
    const bool hot=(state&STATE_SYSTEM_HOTTRACKED)!=0;
    RectF rect(REAL(r.left+1),REAL(r.top+1),REAL(r.right-r.left-2),REAL(r.bottom-r.top-2));
    if(rect.Width<2||rect.Height<2)return;
    Color start(255,disabled?49:hot?123:pressed?73:94,disabled?54:hot?145:pressed?88:112,disabled?60:hot?156:pressed?99:124);
    Color end(255,disabled?32:pressed?37:45,disabled?36:pressed?48:57,disabled?41:pressed?58:67);
    GraphicsPath path;Rounded(path,rect,3.f);
    LinearGradientBrush fill(rect,start,end,LinearGradientModeHorizontal);g.FillPath(&fill,&path);
    Pen edge(disabled?Color(255,64,70,76):thumb?Color(255,125,155,167):Color(255,99,114,124),1.f);g.DrawPath(&edge,&path);
}
void ScrollArrow(Graphics& g, RECT r, bool vertical, bool reverse, DWORD state) {
    if(r.right-r.left<7||r.bottom-r.top<7)return;
    ScrollPiece(g,r,state,false);
    REAL x=REAL(r.left+r.right)/2.f,y=REAL(r.top+r.bottom)/2.f;
    REAL d=(std::min)(3.f,REAL((std::min)(r.right-r.left,r.bottom-r.top))/4.f);
    PointF points[3];
    if(vertical){REAL sign=reverse?1.f:-1.f;points[0]=PointF(x-d,y-sign*d*.6f);points[1]=PointF(x+d,y-sign*d*.6f);points[2]=PointF(x,y+sign*d);}
    else{REAL sign=reverse?1.f:-1.f;points[0]=PointF(x-sign*d*.6f,y-d);points[1]=PointF(x-sign*d*.6f,y+d);points[2]=PointF(x+sign*d,y);}
    SolidBrush fill((state&STATE_SYSTEM_UNAVAILABLE)?Color(255,108,116,124):Color(255,220,227,233));g.FillPolygon(&fill,points,3);
}
bool ReadScrollBar(HWND hwnd,LONG id,const RECT& window,SCROLLBARINFO& info) {
    info={};info.cbSize=sizeof(info);
    if(!GetScrollBarInfo(hwnd,id,&info) || (info.rgstate[0]&(STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_OFFSCREEN)))return false;
    RECT& r=info.rcScrollBar;
    // Reject invalid or unexpected geometry instead of painting over client content.
    if(r.left<window.left||r.top<window.top||r.right>window.right||r.bottom>window.bottom||r.right<=r.left||r.bottom<=r.top)return false;
    OffsetRect(&r,-window.left,-window.top);return true;
}
void PaintScrollBar(HDC dc,const SCROLLBARINFO& info,bool vertical) {
    const RECT& r=info.rcScrollBar; const int w=r.right-r.left,h=r.bottom-r.top;
    HDC mem=CreateCompatibleDC(dc);if(!mem)return;
    HBITMAP bmp=CreateCompatibleBitmap(dc,w,h);if(!bmp){DeleteDC(mem);return;}
    HGDIOBJ old=SelectObject(mem,bmp);
    if(old&&old!=HGDI_ERROR) {
        RECT bar={0,0,w,h};FillRect(mem,&bar,inputBrush);
        {
            Graphics g(mem);g.SetSmoothingMode(SmoothingModeAntiAlias);
            const auto p=ScrollGeometry(bar,vertical,info.dxyLineButton,info.xyThumbTop,info.xyThumbBottom,
                !(info.rgstate[3]&(STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_OFFSCREEN)));
            const DWORD disabled=info.rgstate[0]&STATE_SYSTEM_UNAVAILABLE;
            if(p.hasThumb)ScrollPiece(g,p.thumb,info.rgstate[3]|disabled,true);
            ScrollArrow(g,p.before,vertical,false,info.rgstate[1]|disabled);
            ScrollArrow(g,p.after,vertical,true,info.rgstate[5]|disabled);
        }
        BitBlt(dc,r.left,r.top,w,h,mem,0,0,SRCCOPY);SelectObject(mem,old);
    }
    DeleteObject(bmp);DeleteDC(mem);
}
// A native non-client scrollbar can repaint itself directly (including in its
// modal mouse-tracking loop). Do not paint over its DC. Keep its input/range
// intact and cover only its visible rectangle with a layered sibling window.
// The compositor retains a separate opaque surface, rather than sharing the
// native control's drawing surface. WS_EX_TRANSPARENT on a layered window
// lets mouse input reach the native arrows and thumb underneath.
// resource.rc declares Windows 8+ compatibility for layered child windows.
struct ScrollOverlay {
    HWND window=nullptr;
    RECT position{};
    SCROLLBARINFO info{};
    bool vertical=false,corner=false,visible=false;
};
struct PanelScrollbars {
    HWND owner=nullptr;
    bool addedClip=false,updating=false;
    ScrollOverlay bars[3];
};
PanelScrollbars panelScrollbars[3];
constexpr TCHAR scrollOverlayClass[]=_T("FTP_Metal_Scrollbar_Overlay");
PanelScrollbars* FindPanelScrollbars(HWND hwnd) {
    for(auto& p:panelScrollbars)if(p.owner==hwnd)return &p;
    return nullptr;
}
LRESULT CALLBACK ScrollOverlayProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_NCCREATE){
        auto* create=reinterpret_cast<CREATESTRUCT*>(lp);
        SetWindowLongPtr(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    auto* overlay=reinterpret_cast<ScrollOverlay*>(GetWindowLongPtr(hwnd,GWLP_USERDATA));
    switch(msg){
    case WM_NCHITTEST:return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps={};HDC dc=BeginPaint(hwnd,&ps);
        if(dc&&overlay&&IsMetal()){
            if(overlay->corner){RECT r={};GetClientRect(hwnd,&r);FillRect(dc,&r,inputBrush);}
            else PaintScrollBar(dc,overlay->info,overlay->vertical);
        }
        EndPaint(hwnd,&ps);return 0;
    }
    case WM_NCDESTROY:
        if(overlay&&overlay->window==hwnd){overlay->window=nullptr;overlay->visible=false;}
        SetWindowLongPtr(hwnd,GWLP_USERDATA,0);break;
    default:break;
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}
bool EnsureScrollOverlayClass(){
    HINSTANCE instance=GetModuleHandle(NULL);WNDCLASS wc={};
    if(GetClassInfo(instance,scrollOverlayClass,&wc))return wc.lpfnWndProc==ScrollOverlayProc;
    wc.lpfnWndProc=ScrollOverlayProc;wc.hInstance=instance;wc.lpszClassName=scrollOverlayClass;
    return RegisterClass(&wc)!=0;
}
void HideScrollOverlay(ScrollOverlay& o){
    if(o.window&&o.visible)ShowWindow(o.window,SW_HIDE);
    o.visible=false;
}
bool SameScrollInfo(const SCROLLBARINFO& a,const SCROLLBARINFO& b){
    if(!EqualRect(&a.rcScrollBar,&b.rcScrollBar)||a.dxyLineButton!=b.dxyLineButton||
       a.xyThumbTop!=b.xyThumbTop||a.xyThumbBottom!=b.xyThumbBottom)return false;
    for(int i=0;i<6;++i)if(a.rgstate[i]!=b.rgstate[i])return false;
    return true;
}
void UpdateScrollOverlay(ScrollOverlay& o,HWND parent,RECT r,SCROLLBARINFO info,bool vertical,bool corner){
    const int width=r.right-r.left,height=r.bottom-r.top;
    if(width<=0||height<=0){HideScrollOverlay(o);return;}
    info.rcScrollBar=RECT{0,0,width,height};
    const bool changed=!SameScrollInfo(o.info,info)||o.vertical!=vertical||o.corner!=corner;
    o.info=info;o.vertical=vertical;o.corner=corner;
    if(!o.window){
        o.window=CreateWindowEx(WS_EX_LAYERED|WS_EX_TRANSPARENT,scrollOverlayClass,_T(""),
            WS_CHILD|WS_CLIPSIBLINGS,r.left,r.top,width,height,parent,NULL,GetModuleHandle(NULL),&o);
        if(!o.window)return;
        // Do not display an ordinary GDI overlay if redirection cannot be
        // initialized. The underlying native scrollbar remains functional.
        if(!SetLayeredWindowAttributes(o.window,0,255,LWA_ALPHA)){
            DestroyWindow(o.window);o.window=nullptr;return;
        }
        o.visible=false;
    }
    if(!o.visible||!EqualRect(&o.position,&r)){
        if(!SetWindowPos(o.window,HWND_TOP,r.left,r.top,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW))return;
        o.position=r;o.visible=true;
        InvalidateRect(o.window,NULL,FALSE);UpdateWindow(o.window);
    }else if(changed){InvalidateRect(o.window,NULL,FALSE);UpdateWindow(o.window);}
}
void PaintPanelScrollbars(HWND hwnd){
    auto* panel=FindPanelScrollbars(hwnd);
    if(!panel||panel->updating||!IsMetal()||!IsWindow(hwnd))return;
    struct Guard { bool& busy;explicit Guard(bool& b):busy(b){busy=true;}~Guard(){busy=false;} } guard(panel->updating);
    if(!IsWindowVisible(hwnd)||IsIconic(GetAncestor(hwnd,GA_ROOT))){for(auto& o:panel->bars)HideScrollOverlay(o);return;}
    HWND parent=GetParent(hwnd);RECT window={};if(!parent||!GetWindowRect(hwnd,&window))return;
    const LONG_PTR style=GetWindowLongPtr(hwnd,GWL_STYLE);
    SCROLLBARINFO v={},h={};
    const bool vert=(style&WS_VSCROLL)&&ReadScrollBar(hwnd,OBJID_VSCROLL,window,v);
    const bool horiz=(style&WS_HSCROLL)&&ReadScrollBar(hwnd,OBJID_HSCROLL,window,h);
    auto toParent=[&](RECT r){OffsetRect(&r,window.left,window.top);MapWindowPoints(NULL,parent,reinterpret_cast<POINT*>(&r),2);return r;};
    if(vert)UpdateScrollOverlay(panel->bars[0],parent,toParent(v.rcScrollBar),v,true,false);
    else HideScrollOverlay(panel->bars[0]);
    if(horiz)UpdateScrollOverlay(panel->bars[1],parent,toParent(h.rcScrollBar),h,false,false);
    else HideScrollOverlay(panel->bars[1]);
    if(vert&&horiz){
        RECT r={v.rcScrollBar.left,h.rcScrollBar.top,v.rcScrollBar.right,h.rcScrollBar.bottom};
        UpdateScrollOverlay(panel->bars[2],parent,toParent(r),SCROLLBARINFO{},false,true);
    }else HideScrollOverlay(panel->bars[2]);
}
void RemovePanelScrollbars(HWND hwnd,bool restoreStyle){
    auto* p=FindPanelScrollbars(hwnd);if(!p)return;
    const bool addedClip=p->addedClip;
    p->owner=nullptr;
    for(auto& o:p->bars)if(o.window&&IsWindow(o.window))DestroyWindow(o.window);
    *p=PanelScrollbars{};
    if(restoreStyle&&addedClip&&IsWindow(hwnd)){
        SetWindowLongPtr(hwnd,GWL_STYLE,GetWindowLongPtr(hwnd,GWL_STYLE)&~static_cast<LONG_PTR>(WS_CLIPSIBLINGS));
        SetWindowPos(hwnd,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    }
}
bool ScrollPaintMessage(UINT msg, WPARAM wp, bool console) {
    switch(msg){
    case WM_PAINT:case WM_NCPAINT:case WM_NCACTIVATE:case WM_SIZE:case WM_WINDOWPOSCHANGED:
    case WM_ENABLE:case WM_STYLECHANGED:case WM_THEMECHANGED:case WM_SYSCOLORCHANGE:case WM_SHOWWINDOW:
    case WM_SETFOCUS:case WM_KILLFOCUS:case WM_VSCROLL:case WM_HSCROLL:case WM_MOUSEWHEEL:case WM_MOUSEHWHEEL:
    case WM_NCLBUTTONDOWN:case WM_NCLBUTTONUP:case WM_NCMOUSELEAVE:case WM_NCMOUSEHOVER:case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:case WM_CANCELMODE:case WM_KEYDOWN:case WM_KEYUP:return true;
    case WM_NCMOUSEMOVE:return wp==HTVSCROLL||wp==HTHSCROLL;
    case WM_SETREDRAW:return wp!=0;
    default:break;
    }
    if(console)return msg==WM_SETTEXT||msg==EM_REPLACESEL||msg==EM_SCROLL||msg==EM_LINESCROLL||msg==EM_SCROLLCARET;
    return msg==LVM_SCROLL||msg==LVM_ENSUREVISIBLE;
}
LRESULT CALLBACK ScrollbarProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR console) {
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(hwnd,ScrollbarProc,id);RemovePanelScrollbars(hwnd,false);return DefSubclassProc(hwnd,msg,wp,lp);}
    const LRESULT result=DefSubclassProc(hwnd,msg,wp,lp);
    if(IsMetal()&&ScrollPaintMessage(msg,wp,console!=0))PaintPanelScrollbars(hwnd);
    return result;
}
void ApplyPanelScrollbar(HWND hwnd,bool console) {
    if(!hwnd)return;
    if(IsMetal()){
        auto* p=FindPanelScrollbars(hwnd);
        if(!p){
            if(!EnsureScrollOverlayClass())return;
            for(auto& candidate:panelScrollbars)if(!candidate.owner){p=&candidate;break;}
            if(!p)return;
            p->owner=hwnd;
            const LONG_PTR style=GetWindowLongPtr(hwnd,GWL_STYLE);
            p->addedClip=(style&WS_CLIPSIBLINGS)==0;
            if(p->addedClip){
                SetWindowLongPtr(hwnd,GWL_STYLE,style|WS_CLIPSIBLINGS);
                SetWindowPos(hwnd,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
            }
        }
        if(!SetWindowSubclass(hwnd,ScrollbarProc,scrollbarSubclass,console?1:0)){
            RemovePanelScrollbars(hwnd,true);return;
        }
        PaintPanelScrollbars(hwnd);
    }else{
        RemoveWindowSubclass(hwnd,ScrollbarProc,scrollbarSubclass);
        RemovePanelScrollbars(hwnd,true);
    }
    RedrawWindow(hwnd,NULL,NULL,RDW_INVALIDATE|RDW_FRAME);
}

LRESULT CALLBACK ControlProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR kind) {
    if(msg==WM_NCDESTROY) { RemoveWindowSubclass(hwnd,ControlProc,id); return DefSubclassProc(hwnd,msg,wp,lp); }
    if(!IsMetal()) return DefSubclassProc(hwnd,msg,wp,lp);
    // File lists retain native rendering/interaction; only the grid is custom-drawn.
    if(kind==4) {
        if(msg==WM_PAINT) FitListColumns(hwnd,false);
        return DefSubclassProc(hwnd,msg,wp,lp);
    }
    if(msg==WM_CTLCOLORLISTBOX && kind==2) return reinterpret_cast<LRESULT>(ControlColor(msg,reinterpret_cast<HDC>(wp),reinterpret_cast<HWND>(lp)));
    if(msg==WM_ERASEBKGND) return 1;
    if(msg==WM_PAINT || msg==WM_PRINTCLIENT) {
        PAINTSTRUCT ps={}; HDC dc=msg==WM_PAINT?BeginPaint(hwnd,&ps):reinterpret_cast<HDC>(wp);
        if(dc) {
            RECT r={};GetClientRect(hwnd,&r); HDC mem=CreateCompatibleDC(dc); HBITMAP bmp=mem?CreateCompatibleBitmap(dc,(std::max)(1L,r.right),(std::max)(1L,r.bottom)):NULL;
            HGDIOBJ old=bmp?SelectObject(mem,bmp):NULL; HDC target=old&&old!=HGDI_ERROR?mem:dc;
            if(kind==1) PaintButton(hwnd,target); else if(kind==2) PaintCombo(hwnd,target); else PaintHeader(hwnd,target);
            if(target==mem) { BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY); SelectObject(mem,old); }
            if(bmp) DeleteObject(bmp);
            if(mem) DeleteDC(mem);
        }
        if(msg==WM_PAINT) EndPaint(hwnd,&ps);
        return 0;
    }
    // Keep default input/state transitions, then repaint synchronously: some native
    // controls paint directly during hover, enable/disable, focus and selection.
    LRESULT result=DefSubclassProc(hwnd,msg,wp,lp);
    switch(msg) {
    case WM_ENABLE: case WM_SETTEXT: case WM_SETFONT: case WM_SETFOCUS: case WM_KILLFOCUS:
    case WM_UPDATEUISTATE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
    case WM_MOUSEMOVE: case WM_MOUSEHOVER: case WM_MOUSELEAVE: case WM_MOUSEWHEEL:
    case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR: case WM_CAPTURECHANGED: case WM_CANCELMODE:
    case WM_STYLECHANGED: case WM_THEMECHANGED: case WM_SYSCOLORCHANGE:
    case BM_SETSTATE: case BM_SETCHECK: case BM_SETSTYLE:
    case CB_SETCURSEL: case CB_RESETCONTENT: case CB_SHOWDROPDOWN:
    case CB_ADDSTRING: case CB_INSERTSTRING: case CB_DELETESTRING: case CB_SELECTSTRING:
    case HDM_SETITEMA: case HDM_SETITEMW: case WM_SIZE:
        RefreshControl(hwnd); break;
    default: break;
    }
    return result;
}
// Use the same class/style classification for attachment and redraw.
// This also works with Common Controls v5 without querying subclass exports.
DWORD_PTR PaintKind(HWND hwnd) {
    TCHAR name[32]={}; GetClassName(hwnd,name,32);
    if(_tcsicmp(name,_T("Button"))==0) return 1;
    if(_tcsicmp(name,_T("ComboBox"))==0 && (GetWindowLongPtr(hwnd,GWL_STYLE)&3)==CBS_DROPDOWNLIST) return 2;
    if(_tcsicmp(name,WC_HEADER)==0) return 3;
    if(_tcsicmp(name,WC_LISTVIEW)==0) return 4;
    return 0;
}
BOOL CALLBACK Attach(HWND hwnd,LPARAM) {
    DWORD_PTR kind=PaintKind(hwnd);
    if(kind) { if(IsMetal()) SetWindowSubclass(hwnd,ControlProc,paintSubclass,kind); else RemoveWindowSubclass(hwnd,ControlProc,paintSubclass); }
    return TRUE;
}
LRESULT CALLBACK DialogProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR) {
    if(msg==WM_NCDESTROY) {RemoveWindowSubclass(hwnd,DialogProc,id);return DefSubclassProc(hwnd,msg,wp,lp);}
    if(IsMetal()) {
        if(msg==WM_COMMAND && lp) RefreshControl(reinterpret_cast<HWND>(lp));
        if(msg==WM_ERASEBKGND) { RECT r={};GetClientRect(hwnd,&r);FillRect(reinterpret_cast<HDC>(wp),&r,darkBrush);return 1; }
        if(auto brush=ControlColor(msg,reinterpret_cast<HDC>(wp),reinterpret_cast<HWND>(lp))) return reinterpret_cast<LRESULT>(brush);
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}
}
Style Current(){return current;}
bool IsMetal(){return current==Style::Metal && gdipToken!=0 && darkBrush && inputBrush;}
void Initialize(){
    current=GetPrivateProfileInt(_T("Interface"),_T("Theme"),0,SettingsPath().c_str())==1?Style::Native:Style::Metal;
    GdiplusStartupInput input; if(GdiplusStartup(&gdipToken,&input,NULL)!=Ok) {gdipToken=0;current=Style::Native;return;}
    darkBrush=CreateSolidBrush(dark);inputBrush=CreateSolidBrush(field);
    if(!darkBrush||!inputBrush) current=Style::Native;
    versionFont=CreateFont(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,_T("Segoe UI"));
    consoleFont=CreateFont(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH,_T("Consolas"));
    logo=reinterpret_cast<HICON>(LoadImage(GetModuleHandle(NULL),MAKEINTRESOURCE(101),IMAGE_ICON,LogoSize,LogoSize,LR_DEFAULTCOLOR));
}
void Shutdown(){
    ReleaseBackdrop();
    for(HGDIOBJ o:{reinterpret_cast<HGDIOBJ>(versionFont),reinterpret_cast<HGDIOBJ>(consoleFont),reinterpret_cast<HGDIOBJ>(darkBrush),reinterpret_cast<HGDIOBJ>(inputBrush)}) if(o) DeleteObject(o);
    if(logo) DestroyIcon(logo);
    if(gdipToken) GdiplusShutdown(gdipToken);
    gdipToken=0;
}
bool Select(Style style){
    if(style!=Style::Metal && style!=Style::Native) return false;
    if(style==Style::Metal && (!gdipToken||!darkBrush||!inputBrush)) return false;
    if(!WritePrivateProfileString(_T("Interface"),_T("Theme"),style==Style::Metal?_T("0"):_T("1"),SettingsPath().c_str())) return false;
    current=style; ReleaseBackdrop();return true;
}

namespace {
constexpr int CaptionHeight = 52;
constexpr int CaptionCodes[] = {HTMINBUTTON, HTMAXBUTTON, HTCLOSE};
int captionHot = HTNOWHERE, captionPressed = HTNOWHERE;
LONG topResizeInset = 0;
// Windows 11 may still draw a thin DWM outline after removing the caption.
// Resolve the optional attribute at runtime; older Windows ignores it.
void ApplyDwmBorder(HWND window, bool metal) {
    HMODULE module=LoadLibraryEx(_T("dwmapi.dll"),NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!module) return;
    using SetAttribute = HRESULT (WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
    auto setAttribute=reinterpret_cast<SetAttribute>(reinterpret_cast<void*>(GetProcAddress(module,"DwmSetWindowAttribute")));
    if(setAttribute) {
        constexpr DWORD borderColorAttribute=34; // DWMWA_BORDER_COLOR (Windows 11)
        const DWORD color=metal ? 0xFFFFFFFEu : 0xFFFFFFFFu; // NONE / DEFAULT
        setAttribute(window,borderColorAttribute,&color,sizeof(color));
    }
    FreeLibrary(module);
}
RECT CaptionButtonRect(int width, int index) {
    const int left = width-12-CaptionButtonsWidth+index*44+4;
    return RECT{left,10,left+40,40};
}
int CaptionHit(int width, POINT point) {
    if (point.y < 0 || point.y >= CaptionHeight || point.x < 0 || point.x >= width) return HTCLIENT;
    for(int i=0;i<3;++i) {
        RECT r=CaptionButtonRect(width,i);
        if(PtInRect(&r,point)) return CaptionCodes[i];
    }
    if(point.x>=LogoX && point.x<LogoX+LogoHitSize && point.y>=LogoHitY && point.y<LogoHitY+LogoHitSize) return HTSYSMENU;
    // The existing combo controls and their dropdowns retain normal client input.
    if(point.x>=width-12-CaptionButtonsWidth-100-16-112) return HTCLIENT;
    return HTCAPTION;
}
bool IsCaptionButton(int hit) { return hit==HTMINBUTTON || hit==HTMAXBUTTON || hit==HTCLOSE; }
int CaptionAtScreen(HWND window, LPARAM lp) {
    POINT pt={static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
    ScreenToClient(window,&pt); RECT r={}; GetClientRect(window,&r);
    return CaptionHit(r.right,pt);
}
void InvalidateCaption(HWND window) {
    RECT r={}; GetClientRect(window,&r); r.top=0; r.bottom=CaptionHeight;
    InvalidateRect(window,&r,FALSE);
}
// Hover/press invalidates only the three button rectangles, not the header or combos.
RECT CaptionButtonsPaintRect(int width) {
    RECT first=CaptionButtonRect(width,0), last=CaptionButtonRect(width,2);
    return RECT{first.left-1,first.top-1,last.right+1,last.bottom+1};
}
void InvalidateCaptionButtons(HWND window) {
    RECT r={}; GetClientRect(window,&r); r=CaptionButtonsPaintRect(r.right);
    InvalidateRect(window,&r,FALSE);
}
void SetCaptionHot(HWND window,int hit) {
    if(!IsCaptionButton(hit)) hit=HTNOWHERE;
    if(captionHot!=hit){captionHot=hit;InvalidateCaptionButtons(window);}
}
UINT CaptionCommand(int hit, bool maximized) {
    if(hit==HTMINBUTTON) return SC_MINIMIZE;
    if(hit==HTMAXBUTTON) return maximized ? SC_RESTORE : SC_MAXIMIZE;
    if(hit==HTCLOSE) return SC_CLOSE;
    return 0;
}
void OpenCaptionMenu(HWND window, POINT at) {
    HMENU menu=GetSystemMenu(window,FALSE); if(!menu) return;
    const bool zoom=IsZoomed(window)!=FALSE;
    const UINT enabled=MF_BYCOMMAND|MF_ENABLED, disabled=MF_BYCOMMAND|MF_GRAYED;
    EnableMenuItem(menu,SC_RESTORE,zoom?enabled:disabled);
    EnableMenuItem(menu,SC_MOVE,zoom?disabled:enabled);
    EnableMenuItem(menu,SC_SIZE,zoom?disabled:enabled);
    EnableMenuItem(menu,SC_MINIMIZE,enabled);
    EnableMenuItem(menu,SC_MAXIMIZE,zoom?disabled:enabled);
    UINT cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,at.x,at.y,0,window,NULL);
    if(cmd) PostMessage(window,WM_SYSCOMMAND,cmd,0);
}
void PaintCaptionButtons(HWND window,HDC dc,int width) {
    Graphics g(dc); g.SetSmoothingMode(SmoothingModeAntiAlias);
    // Restore the exact header gradient under the buttons in the back buffer.
    // The old hover/pressed pixels must not survive the next frame.
    RECT area=CaptionButtonsPaintRect(width);
    RectF plate(0,0,REAL(width),52.f);
    LinearGradientBrush brush(plate,Color(255,45,49,54),Color(255,10,12,15),LinearGradientModeVertical);
    g.FillRectangle(&brush,RectF(REAL(area.left),REAL(area.top),REAL(area.right-area.left),REAL(area.bottom-area.top)));
    for(int i=0;i<3;++i) {
        RECT r=CaptionButtonRect(width,i);
        const bool pushed=captionPressed==CaptionCodes[i] && captionHot==CaptionCodes[i];
        MetalShape(g,RectF(REAL(r.left),REAL(r.top),REAL(r.right-r.left-1),REAL(r.bottom-r.top-1)),5,pushed,false);
        const REAL x=REAL((r.left+r.right)/2), y=REAL((r.top+r.bottom)/2);
        Pen ink(Color(255,17,22,27),1.6f);
        if(i==0) g.DrawLine(&ink,x-6,y+4,x+6,y+4);
        else if(i==1) {
            if(IsZoomed(window)){g.DrawRectangle(&ink,x-3,y-6,9.f,9.f); SolidBrush b(Color(255,168,177,185));g.FillRectangle(&b,x-6,y-3,9.f,9.f);g.DrawRectangle(&ink,x-6,y-3,9.f,9.f);}
            else g.DrawRectangle(&ink,x-6,y-5,12.f,10.f);
        } else {g.DrawLine(&ink,x-5,y-5,x+5,y+5);g.DrawLine(&ink,x+5,y-5,x-5,y+5);}
        if(captionHot==CaptionCodes[i]) {Pen rim(Color(255,75,218,237),1.f);g.DrawLine(&rim,REAL(r.left+5),REAL(r.bottom-3),REAL(r.right-5),REAL(r.bottom-3));}
    }
}
}
void RefreshWindowBorder(HWND window) {
    if(IsMetal()) ApplyDwmBorder(window,true);
}
void ApplyWindowFrame(HWND window) {
    if(GetCapture()==window && IsCaptionButton(captionPressed)) ReleaseCapture();
    captionHot=captionPressed=HTNOWHERE;
    if(!IsMetal()) topResizeInset=0;
    LONG_PTR style=GetWindowLongPtr(window,GWL_STYLE);
    const LONG_PTR desired=IsMetal() ? style&~static_cast<LONG_PTR>(WS_CAPTION) : style|WS_CAPTION;
    if(style!=desired) {
        SetWindowLongPtr(window,GWL_STYLE,desired);
        SetWindowPos(window,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    }
    if(style!=desired) ApplyDwmBorder(window,IsMetal());
    if(!IsMetal() && style!=desired) GetSystemMenu(window,TRUE); // restore default menu enablement
    InvalidateCaption(window);
}
bool HandleTitleBarMessage(HWND window, UINT message, WPARAM wp, LPARAM lp, LRESULT& result) {
    if(!IsMetal()) return false;
    result=0;
    switch(message) {
    case WM_NCACTIVATE:
        // Update the OS activation state without letting it repaint a native
        // caption over our custom header. Minimized windows stay native.
        if(IsIconic(window)) return false;
        result=DefWindowProc(window,message,wp,static_cast<LPARAM>(-1));
        RefreshWindowBorder(window);
        InvalidateCaption(window);
        return true;
    case WM_DWMCOMPOSITIONCHANGED:
        RefreshWindowBorder(window);
        return false;
    case WM_NCCALCSIZE: {
        // Keep the side and bottom resize frame; let the custom header occupy
        // the former top non-client inset. Maximized windows retain the native
        // insets so the client area remains within the monitor work area.
        if(!lp || (GetWindowLongPtr(window,GWL_STYLE)&WS_CAPTION)) return false;
        if(IsZoomed(window)) return false;
        RECT* client=wp ? &reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0]
                        : reinterpret_cast<RECT*>(lp);
        const LONG originalTop=client->top;
        DefWindowProc(window,message,wp,lp);
        topResizeInset=(std::min)(6L,(std::max)(0L,client->top-originalTop));
        client->top=originalTop;
        return true; // WVR flags are not needed; repaint after geometry changes
    }
    case WM_NCHITTEST: {
        LRESULT native=DefWindowProc(window,message,wp,lp);
        if(!IsZoomed(window) && topResizeInset>0) {
            POINT pt={static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
            ScreenToClient(window,&pt);
            RECT client={};GetClientRect(window,&client);
            if(pt.y>=0 && pt.y<topResizeInset) {
                if(native==HTLEFT || native==HTTOPLEFT || (native==HTCLIENT && pt.x<topResizeInset)) {result=HTTOPLEFT;return true;}
                if(native==HTRIGHT || native==HTTOPRIGHT || (native==HTCLIENT && pt.x>=client.right-topResizeInset)) {result=HTTOPRIGHT;return true;}
                if(native==HTCLIENT || native==HTTOP) {result=HTTOP;return true;}
            }
        }
        if(native!=HTCLIENT) {result=native;return true;} // native resize borders
        result=CaptionAtScreen(window,lp); return true;
    }
    case WM_NCMOUSEMOVE: {
        const int hit=static_cast<int>(wp);
        SetCaptionHot(window,hit);
        if(IsCaptionButton(hit)) {TRACKMOUSEEVENT t={sizeof(t),TME_LEAVE|TME_NONCLIENT,window,0};TrackMouseEvent(&t);}
        return false; // allow Windows to handle its nonclient hover/Snap path
    }
    case WM_NCMOUSELEAVE: SetCaptionHot(window,HTNOWHERE);return false;
    case WM_NCLBUTTONDOWN:
        if(IsCaptionButton(static_cast<int>(wp))) {
            captionPressed=static_cast<int>(wp);SetCaptionHot(window,captionPressed);
            SetCapture(window);InvalidateCaptionButtons(window);return true;
        }
        if(wp==HTSYSMENU) {POINT pt={16,CaptionHeight};ClientToScreen(window,&pt);OpenCaptionMenu(window,pt);return true;}
        return false; // HTCAPTION drag via DefWindowProc
    case WM_NCLBUTTONDBLCLK:
        if(wp==HTCAPTION) {PostMessage(window,WM_SYSCOMMAND,IsZoomed(window)?SC_RESTORE:SC_MAXIMIZE,0);return true;}
        if(wp==HTSYSMENU) {PostMessage(window,WM_SYSCOMMAND,SC_CLOSE,0);return true;}
        return false;
    case WM_NCRBUTTONUP:
        if(wp==HTCAPTION||wp==HTSYSMENU) {POINT pt={static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};OpenCaptionMenu(window,pt);return true;}
        return false;
    case WM_SYSKEYDOWN:
        if(wp==VK_SPACE && (lp & (1L<<29))) {POINT pt={16,CaptionHeight};ClientToScreen(window,&pt);OpenCaptionMenu(window,pt);return true;}
        return false;
    case WM_SYSCHAR: if(wp==VK_SPACE) return true;return false;
    case WM_SYSCOMMAND:
        if((wp & 0xFFF0)==SC_KEYMENU && lp==VK_SPACE) {POINT pt={16,CaptionHeight};ClientToScreen(window,&pt);OpenCaptionMenu(window,pt);return true;}
        return false;
    case WM_MOUSEMOVE:
        if(IsCaptionButton(captionPressed)) {RECT r={};GetClientRect(window,&r);POINT pt={static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};SetCaptionHot(window,CaptionHit(r.right,pt));return true;}
        return false;
    case WM_LBUTTONUP: case WM_NCLBUTTONUP:
        if(IsCaptionButton(captionPressed)) {
            POINT pt={static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};if(message==WM_NCLBUTTONUP)ScreenToClient(window,&pt);
            RECT r={};GetClientRect(window,&r);const int pressed=captionPressed;const int hit=CaptionHit(r.right,pt);
            captionPressed=HTNOWHERE;if(GetCapture()==window)ReleaseCapture();SetCaptionHot(window,HTNOWHERE);InvalidateCaptionButtons(window);
            if(pressed==hit) {UINT cmd=CaptionCommand(hit,IsZoomed(window)!=FALSE);if(cmd)PostMessage(window,WM_SYSCOMMAND,cmd,0);}
            return true;
        } return false;
    case WM_CANCELMODE:
        if(IsCaptionButton(captionPressed)&&GetCapture()==window)ReleaseCapture();
        captionPressed=captionHot=HTNOWHERE;InvalidateCaptionButtons(window);return false;
    case WM_CAPTURECHANGED:
        if(IsCaptionButton(captionPressed)){captionPressed=captionHot=HTNOWHERE;InvalidateCaptionButtons(window);}return false;
    default: return false;
    }
}

void InvalidateLayout(){ReleaseBackdrop();}
void ApplyMain(HWND window,HWND localList,HWND remoteList,HWND log){
    ReleaseBackdrop();
    HWND lists[]={localList,remoteList};
    for(int i=0;i<2;++i){ HWND h=lists[i]; if(!h)continue; auto& o=original[i];
        if(o.window!=h) o={h,ListView_GetBkColor(h),ListView_GetTextColor(h),ListView_GetTextBkColor(h),static_cast<DWORD>(ListView_GetExtendedListViewStyle(h)),-1,false};
        ListView_SetExtendedListViewStyleEx(h,LVS_EX_GRIDLINES,IsMetal()?0:(o.extended & LVS_EX_GRIDLINES));
        o.fittedWidth=-1;
        ListView_SetBkColor(h,IsMetal()?field:o.background); ListView_SetTextColor(h,IsMetal()?silver:o.text); ListView_SetTextBkColor(h,IsMetal()?field:o.textBackground);
    }
    if(log){ if(!logFont) logFont=reinterpret_cast<HFONT>(SendMessage(log,WM_GETFONT,0,0)); SendMessage(log,WM_SETFONT,reinterpret_cast<WPARAM>(IsMetal()&&consoleFont?consoleFont:logFont),TRUE); }
    EnumChildWindows(window,Attach,0);
    for(HWND h:lists) ApplyPanelScrollbar(h,false);
    ApplyPanelScrollbar(log,true);
    if(IsMetal()) for(HWND h:lists) FitListColumns(h,true);
    RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
// A closed combo/button is repainted even when the native control sends a
// synchronous notification that starts an operation in its owner.
void RefreshControl(HWND hwnd) {
    if(!IsMetal() || !hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd)) return;
    const DWORD_PTR kind=PaintKind(hwnd);
    if(!kind || kind==4) return;
    RedrawWindow(hwnd,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW|RDW_NOERASE);
}
void FitListColumns(HWND list,bool force) {
    if(!IsMetal() || !list) return;
    ListColors* state=nullptr;
    for(auto& o:original) if(o.window==list) {state=&o;break;}
    if(!state || state->fitting) return;
    RECT client={}; GetClientRect(list,&client);
    int width=client.right-client.left;
    if(width<=0 || (!force && state->fittedWidth==width)) return;
    HWND header=ListView_GetHeader(list);
    if(!header || Header_GetItemCount(header)!=5) return;
    state->fitting=true;
    // GetClientRect already excludes a visible non-client vertical scrollbar.
    // Do not subtract SM_CXVSCROLL a second time.
    for(int pass=0;pass<2;++pass) {
        state->fittedWidth=width;
        const int widths[]={ (std::max)(1,width-373),80,80,143,70 };
        for(int i=0;i<5;++i) if(ListView_GetColumnWidth(list,i)!=widths[i]) ListView_SetColumnWidth(list,i,widths[i]);
        GetClientRect(list,&client); int next=client.right-client.left;
        if(next<=0 || next==width) break;
        width=next;
    }
    state->fitting=false;
}
LRESULT ListGrid(NMLVCUSTOMDRAW* draw) {
    if(!IsMetal() || !draw) return CDRF_DODEFAULT;
    if(draw->nmcd.dwDrawStage==CDDS_PREPAINT) return CDRF_NOTIFYPOSTPAINT;
    if(draw->nmcd.dwDrawStage!=CDDS_POSTPAINT) return CDRF_DODEFAULT;
    HWND list=draw->nmcd.hdr.hwndFrom, header=ListView_GetHeader(list);
    HDC dc=draw->nmcd.hdc; RECT client={}, hr={};
    if(!header || !dc || !GetClientRect(list,&client) || !GetWindowRect(header,&hr)) return CDRF_DODEFAULT;
    MapWindowPoints(NULL,list,reinterpret_cast<POINT*>(&hr),2);
    int saved=SaveDC(dc); if(!saved) return CDRF_DODEFAULT;
    IntersectClipRect(dc,client.left,(std::max)(client.top,hr.bottom),client.right,client.bottom);
    HPEN pen=CreatePen(PS_SOLID,1,RGB(43,49,56));
    if(pen) {
        SelectObject(dc,pen);
        int columns=Header_GetItemCount(header);
        for(int i=0;i<columns;++i) {
            RECT r={}; if(!Header_GetItemRect(header,i,&r)) continue;
            MapWindowPoints(header,list,reinterpret_cast<POINT*>(&r),2);
            int x=r.right-1;
            if(x>=client.left && x<client.right) {MoveToEx(dc,x,hr.bottom,NULL);LineTo(dc,x,client.bottom);}
        }
        int first=(std::max)(0,static_cast<int>(ListView_GetTopIndex(list)));
        int last=(std::min)(static_cast<int>(ListView_GetItemCount(list)),first+(std::max)(0,static_cast<int>(ListView_GetCountPerPage(list)))+2);
        for(int i=first;i<last;++i) {
            RECT r={}; if(!ListView_GetItemRect(list,i,&r,LVIR_BOUNDS)) continue;
            int y=r.bottom-1;
            if(y>=hr.bottom && y<client.bottom) {MoveToEx(dc,client.left,y,NULL);LineTo(dc,client.right,y);}
        }
    }
    RestoreDC(dc,saved); if(pen) DeleteObject(pen);
    return CDRF_DODEFAULT;
}
void ApplyDialog(HWND window){if(!IsMetal())return;EnumChildWindows(window,Attach,0);SetWindowSubclass(window,DialogProc,dialogSubclass,0);RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);}
HBRUSH ControlColor(UINT msg,HDC dc,HWND control){
    if(!IsMetal() || !dc) return NULL;
    if(msg!=WM_CTLCOLORSTATIC && msg!=WM_CTLCOLOREDIT && msg!=WM_CTLCOLORLISTBOX && msg!=WM_CTLCOLORBTN && msg!=WM_CTLCOLORDLG) return NULL;
    TCHAR klass[32]={}; if(control) GetClassName(control,klass,32);
    bool edit=msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX||_tcsicmp(klass,_T("Edit"))==0;
    SetTextColor(dc,silver);SetBkColor(dc,edit?field:dark);SetBkMode(dc,OPAQUE);return edit?inputBrush:darkBrush;
}
namespace {
void DrawBackdrop(HDC dc, HWND window, RECT r, HWND localList, HWND remoteList, HWND log, HWND connectionBottom) {
    FillRect(dc,&r,darkBrush);
    {Graphics g(dc);g.SetSmoothingMode(SmoothingModeAntiAlias);
        if(r.right>20) {
            RectF plate(0,0,REAL(r.right),52.f);
            LinearGradientBrush brush(plate,Color(255,45,49,54),Color(255,10,12,15),LinearGradientModeVertical);
            g.FillRectangle(&brush,plate);
        }
        RECT conn=ChildRect(window,connectionBottom);Frame(g,RECT{5,62,r.right-5,conn.bottom+7});
        for(HWND list:{localList,remoteList,log}) {
            RECT b=ChildRect(window,list);b.left-=5;b.right+=5;b.top-=32;b.bottom+=5;Frame(g,b);
            if(b.right-b.left>28){Pen accent(Color(220,50,175,195),1);g.DrawLine(&accent,REAL(b.left+9),REAL(b.top+28),REAL(b.right-9),REAL(b.top+28));}
        }
    }
    if(logo) DrawIconEx(dc,LogoX,LogoY,logo,LogoSize,LogoSize,0,NULL,DI_NORMAL);
    int saved=SaveDC(dc);SetBkMode(dc,TRANSPARENT);
    if(versionFont)SelectObject(dc,versionFont);
    SetTextColor(dc,RGB(142,213,225));RECT version={68,8,210,47};Text v=_T("v")+FromBytes(FTP_VERSION_STRING);
    DrawText(dc,v.c_str(),-1,&version,DT_LEFT|DT_VCENTER|DT_SINGLELINE);if(saved)RestoreDC(dc,saved);
}
}
void PaintMain(HWND window,HWND localList,HWND remoteList,HWND log,HWND connectionBottom,HWND /*themeLabel*/){
    PAINTSTRUCT ps={};HDC dc=BeginPaint(window,&ps);RECT r={};GetClientRect(window,&r);
    if(dc && r.right>0 && r.bottom>0){
        // Static chrome is cached by size; invalidation from children never redraws gradients.
        if(!backdropDC || backdropSize.cx!=r.right || backdropSize.cy!=r.bottom){
            ReleaseBackdrop();backdropDC=CreateCompatibleDC(dc);
            if(backdropDC) backdropBitmap=CreateCompatibleBitmap(dc,r.right,r.bottom);
            if(backdropBitmap) backdropOld=SelectObject(backdropDC,backdropBitmap);
            if(backdropOld && backdropOld!=HGDI_ERROR){
                backdropSize={r.right,r.bottom};DrawBackdrop(backdropDC,window,r,localList,remoteList,log,connectionBottom);
            }else ReleaseBackdrop();
        }
        if(backdropDC) {
            // Compose the complete caption in memory before the single screen blit.
            // Never expose the intermediate bare background on pointer movement.
            if(ps.rcPaint.top<CaptionHeight) PaintCaptionButtons(window,backdropDC,r.right);
            BitBlt(dc,ps.rcPaint.left,ps.rcPaint.top,ps.rcPaint.right-ps.rcPaint.left,ps.rcPaint.bottom-ps.rcPaint.top,backdropDC,ps.rcPaint.left,ps.rcPaint.top,SRCCOPY);
        } else {
            DrawBackdrop(dc,window,r,localList,remoteList,log,connectionBottom);
            if(ps.rcPaint.top<CaptionHeight) PaintCaptionButtons(window,dc,r.right);
        }
    }
    EndPaint(window,&ps);
}
}
