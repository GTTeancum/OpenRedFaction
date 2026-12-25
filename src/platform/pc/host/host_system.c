/* PC host: program entry, window, drives, kernel calls and console memory. */
#include "host.h"
#include <hal/debug.h>
#include <hal/video.h>
#include <nxdk/mount.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <windowsx.h>
#include <direct.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
HWND host_window;
char host_root[MAX_PATH],host_shot_folder[MAX_PATH];
uint32_t host_shot_every,host_shot_limit;char host_sound_file[MAX_PATH];int host_window_test;
static CRITICAL_SECTION log_lock,irql_lock;
/* ---- time ---- */
static double clock_scale;static LONGLONG clock_start;
double host_seconds(void){LARGE_INTEGER n;QueryPerformanceCounter(&n);return (double)(n.QuadPart-clock_start)*clock_scale;}
uint64_t rf_host_cycles(void){return (uint64_t)(host_seconds()*733333333.0)+1;}
DWORD rf_host_ticks(void){return (DWORD)(uint64_t)(host_seconds()*1000.0)+1000u;}
/* ---- log ---- */
void host_log(const char *format,...)
{
    va_list a;EnterCriticalSection(&log_lock);
    va_start(a,format);vfprintf(stdout,format,a);va_end(a);fputc('\n',stdout);fflush(stdout);
    LeaveCriticalSection(&log_lock);
}
void debugPrint(const char *format,...)
{
    char text[512];va_list a;va_start(a,format);vsnprintf(text,sizeof(text),format,a);va_end(a);
    host_log("STOP: %s",text);
    if(host_window && IsWindowVisible(host_window))MessageBoxA(host_window,text,"OpenRedFaction",MB_OK|MB_ICONERROR);
    ExitProcess(2);
}
/* ---- drives: D: is the game folder, R: and S: its "saves" folder ---- */
static const char *host_path(const char *path,char out[MAX_PATH])
{
    char *p;size_t used;
    if(!path || path[1]!=':' || (path[2]!='\\' && path[2]!='/') || !strchr("DRSdrs",path[0]))return path;
    /* A real path on the PC's own D: drive that is already in the game folder. */
    if(!_strnicmp(path,host_root,strlen(host_root)))return path;
    used=(size_t)snprintf(out,MAX_PATH,"%s%s%s",host_root,(path[0]|32)=='d'?"":"\\saves",path+2);
    if(used>=MAX_PATH)return "";
    for(p=out;*p;p++)if(*p=='/')*p='\\';
    if(used && out[used-1]=='\\')out[used-1]=0;
    return out;
}
FILE *rf_host_fopen(const char *path,const char *mode){char p[MAX_PATH];return fopen(host_path(path,p),mode);}
int rf_host_remove(const char *path){char p[MAX_PATH];return remove(host_path(path,p));}
int rf_host_rename(const char *from,const char *to){char a[MAX_PATH],b[MAX_PATH];return rename(host_path(from,a),host_path(to,b));}
HANDLE rf_host_CreateFileA(LPCSTR n,DWORD a,DWORD s,LPSECURITY_ATTRIBUTES q,DWORD c,DWORD f,HANDLE t)
{char p[MAX_PATH];return CreateFileA(host_path(n,p),a,s,q,c,f,t);}
DWORD rf_host_GetFileAttributesA(LPCSTR n){char p[MAX_PATH];return GetFileAttributesA(host_path(n,p));}
BOOL rf_host_GetFileAttributesExA(LPCSTR n,GET_FILEEX_INFO_LEVELS l,LPVOID d){char p[MAX_PATH];return GetFileAttributesExA(host_path(n,p),l,d);}
static uint32_t mounted;
bool nxMountDrive(char letter,const char *path)
{
    uint32_t bit=1u<<((letter|32)-'a');(void)path;
    if(mounted&bit){SetLastError(ERROR_ALREADY_EXISTS);return false;}
    mounted|=bit;return true;
}
bool nxUnmountDrive(char letter){uint32_t bit=1u<<((letter|32)-'a');if(!(mounted&bit))return false;mounted&=~bit;return true;}
void RtlInitAnsiString(ANSI_STRING *s,PCSTR t){s->Buffer=(PSTR)t;s->Length=(USHORT)(t?strlen(t):0);s->MaximumLength=(USHORT)(s->Length+1);}
ULONG RtlNtStatusToDosError(NTSTATUS s){return NT_SUCCESS(s)?0:(ULONG)s&0xffffu;}
/* Failures carry the Win32 code, as RtlNtStatusToDosError above returns it. */
static NTSTATUS host_status(void){return (NTSTATUS)(0xC0070000u|(GetLastError()&0xffffu));}
NTSTATUS NtCreateFile(HANDLE *file,ACCESS_MASK access,OBJECT_ATTRIBUTES *o,IO_STATUS_BLOCK *io,
    LARGE_INTEGER *size,ULONG flags,ULONG share,ULONG disposition,ULONG options)
{
    char p[MAX_PATH];const char *path=host_path(o->ObjectName->Buffer,p);(void)size;(void)flags;
    if((options&FILE_DIRECTORY_FILE) && disposition==FILE_OPEN_IF && !CreateDirectoryA(path,NULL) &&
       GetLastError()!=ERROR_ALREADY_EXISTS)return host_status();
    *file=CreateFileA(path,access,share|FILE_SHARE_WRITE,NULL,disposition==FILE_OPEN_IF && !(options&FILE_DIRECTORY_FILE)?OPEN_ALWAYS:OPEN_EXISTING,
        options&FILE_DIRECTORY_FILE?FILE_FLAG_BACKUP_SEMANTICS:FILE_ATTRIBUTE_NORMAL,NULL);
    if(*file==INVALID_HANDLE_VALUE){NTSTATUS s=host_status();*file=NULL;return s;}
    if(io){io->Status=STATUS_SUCCESS;io->Information=0;}
    return STATUS_SUCCESS;
}
NTSTATUS NtReadFile(HANDLE file,HANDLE event,PVOID apc,PVOID context,IO_STATUS_BLOCK *io,PVOID data,ULONG bytes,LARGE_INTEGER *at)
{
    OVERLAPPED o={0};DWORD read=0;(void)event;(void)apc;(void)context;
    if(at){o.Offset=at->LowPart;o.OffsetHigh=(DWORD)at->HighPart;}
    if(!ReadFile(file,data,bytes,&read,at?&o:NULL))return GetLastError()==ERROR_HANDLE_EOF?STATUS_END_OF_FILE:host_status();
    io->Information=read;io->Status=STATUS_SUCCESS;return read || !bytes?STATUS_SUCCESS:STATUS_END_OF_FILE;
}
NTSTATUS NtClose(HANDLE file){return CloseHandle(file)?STATUS_SUCCESS:host_status();}
NTSTATUS NtFlushBuffersFile(HANDLE file,IO_STATUS_BLOCK *io){io->Status=FlushFileBuffers(file)?STATUS_SUCCESS:host_status();return io->Status;}
NTSTATUS NtWaitForSingleObject(HANDLE file,BOOLEAN alertable,LARGE_INTEGER *timeout)
{(void)alertable;(void)timeout;WaitForSingleObject(file,INFINITE);return STATUS_SUCCESS;}
NTSTATUS NtSetInformationFile(HANDLE file,IO_STATUS_BLOCK *io,PVOID data,ULONG bytes,ULONG kind)
{
    if(kind!=FileEndOfFileInformation || bytes!=sizeof(FILE_END_OF_FILE_INFORMATION))return STATUS_INVALID_PARAMETER;
    io->Status=SetFilePointerEx(file,((FILE_END_OF_FILE_INFORMATION *)data)->EndOfFile,NULL,FILE_BEGIN) && SetEndOfFile(file)?STATUS_SUCCESS:host_status();
    return io->Status;
}
KIRQL KeRaiseIrqlToDpcLevel(void){EnterCriticalSection(&irql_lock);return 0;}
void KfLowerIrql(KIRQL irql){(void)irql;LeaveCriticalSection(&irql_lock);}
void MmLockUnlockBufferPages(PVOID a,SIZE_T b,BOOLEAN u){(void)a;(void)b;(void)u;}
/* ---- console memory: 64 MB at its own addresses, so "& 0x03ffffff" and
 * "| 0x80000000" mean what they mean on the Xbox. Page granular first fit.
 * Only GPU-visible blocks live here; the C heap uses ordinary PC memory. */
#define PAGES (HOST_MEMORY_BYTES/4096u)
static uint32_t page_blocks[PAGES]; /* pages of the block starting here; ~0 inside one */
static uint32_t page_versions[PAGES],pages_used,scan_epoch=1,page_epochs[PAGES],version_next;
static CRITICAL_SECTION memory_lock;
static int memory_open(void)
{
    void *p=VirtualAlloc((void *)HOST_MEMORY_BASE,HOST_MEMORY_BYTES,MEM_RESERVE|MEM_COMMIT|MEM_WRITE_WATCH,PAGE_READWRITE);
    uint32_t i;
    if(p!=(void *)HOST_MEMORY_BASE)return 0;
    for(i=0;i<16;i++)page_blocks[i]=~0u; /* the console's first pages are never handed out */
    pages_used=16;return 1;
}
PVOID MmAllocateContiguousMemoryEx(SIZE_T bytes,ULONG_PTR low,ULONG_PTR high,ULONG_PTR align,ULONG protect)
{
    uint32_t need=(uint32_t)((bytes+4095u)/4096u),at,run=0,step=align>4096?(uint32_t)(align/4096u):1u,last=PAGES,i;PVOID out=NULL;(void)low;(void)protect;
    if(!need || need>PAGES)return NULL;
    if(high && high/4096u+1u<last)last=(uint32_t)(high/4096u)+1u;
    EnterCriticalSection(&memory_lock);
    /* Top down like the kernel, which keeps large low ranges open longest. */
    for(at=last;at-->0;) {
        run=page_blocks[at]?0:run+1;
        if(run>=need && !(at%step)) {
            page_blocks[at]=need;for(i=1;i<need;i++)page_blocks[at+i]=~0u;
            pages_used+=need;out=(PVOID)(HOST_MEMORY_BASE+at*4096u);break;
        }
    }
    LeaveCriticalSection(&memory_lock);
    if(!out)host_log("GPU memory: no room for %u KB (%u of 16384 pages used)",need*4u,pages_used);
    return out;
}
PVOID MmAllocateContiguousMemory(SIZE_T bytes){return MmAllocateContiguousMemoryEx(bytes,0,0,0,PAGE_READWRITE);}
SIZE_T MmQueryAllocationSize(PVOID memory)
{uint32_t at=((uint32_t)memory-HOST_MEMORY_BASE)/4096u;return at<PAGES && page_blocks[at]!=~0u?(SIZE_T)page_blocks[at]*4096u:0;}
void MmFreeContiguousMemory(PVOID memory)
{
    uint32_t at=((uint32_t)memory-HOST_MEMORY_BASE)/4096u,n;
    if(!memory)return;
    EnterCriticalSection(&memory_lock);
    n=at<PAGES?page_blocks[at]:0;
    if(!n || n==~0u)host_log("GPU memory: bad free of %p",memory);
    else {pages_used-=n;while(n--)page_blocks[at+n]=0;}
    LeaveCriticalSection(&memory_lock);
}
NTSTATUS MmQueryStatistics(MM_STATISTICS *s)
{
    /* The C heap is not in this figure, so levels see more room than a console has. */
    s->TotalPhysicalPages=16384;s->AvailablePages=PAGES-pages_used;
    s->VirtualMemoryBytesCommitted=s->VirtualMemoryBytesReserved=0;
    s->CachePagesCommitted=s->PoolPagesCommitted=s->StackPagesCommitted=s->ImagePagesCommitted=0;return STATUS_SUCCESS;
}
void host_pages_changed(void){++scan_epoch;}
/* A number that grows whenever the CPU has written any page of the range. */
uint32_t host_page_version(uint32_t address,uint32_t bytes)
{
    uint32_t first=(address-HOST_MEMORY_BASE)/4096u,last=(address+(bytes?bytes-1:0)-HOST_MEMORY_BASE)/4096u,i,newest=0,stale=0;
    if(first>=PAGES)return 0;
    if(last>=PAGES)last=PAGES-1;
    for(i=first;i<=last;i++)if(page_epochs[i]!=scan_epoch)stale=1;
    if(stale) {
        static PVOID hits[PAGES];ULONG_PTR count=PAGES;DWORD unit;
        if(GetWriteWatch(WRITE_WATCH_FLAG_RESET,(PVOID)(HOST_MEMORY_BASE+first*4096u),(SIZE_T)(last-first+1)*4096u,hits,&count,&unit))count=0;
        if(count){++version_next;for(i=0;i<count;i++)page_versions[((uint32_t)hits[i]-HOST_MEMORY_BASE)/4096u]=version_next;}
        for(i=first;i<=last;i++)page_epochs[i]=scan_epoch;
    }
    for(i=first;i<=last;i++)if(page_versions[i]>newest)newest=page_versions[i];
    return newest+1;
}
/* ---- picture before the renderer opens (the start-up wheel) ---- */
static VIDEO_MODE video_mode={640,480,32,60};static unsigned char *video_buffer;
int host_cpu_picture=1; /* cleared by pb_init */
DWORD XVideoGetEncoderSettings(void){return AV_PACK_HDTV|VIDEO_MODE_480P|VIDEO_MODE_720P;}
VIDEO_MODE XVideoGetMode(void){return video_mode;}
unsigned char *XVideoGetFB(void){return video_buffer;}
void XVideoSetFlickerFilter(int level){(void)level;}
void XVideoSetSoftenFilter(BOOL enable){(void)enable;}
BOOL XVideoSetMode(int width,int height,int bpp,int refresh)
{
    (void)refresh;
    if(video_buffer)MmFreeContiguousMemory(video_buffer);
    video_buffer=MmAllocateContiguousMemory((SIZE_T)width*height*((bpp+7)/8));
    if(!video_buffer)return FALSE;
    memset(video_buffer,0,(size_t)width*height*((bpp+7)/8));
    video_mode.width=width;video_mode.height=height;video_mode.bpp=bpp;return TRUE;
}
static void cpu_picture_paint(HDC dc)
{
    struct {BITMAPINFOHEADER h;DWORD mask[3];} info={0};RECT r;
    GetClientRect(host_window,&r);
    if(!host_cpu_picture || !video_buffer)return;
    info.h.biSize=sizeof(info.h);info.h.biWidth=video_mode.width;info.h.biHeight=-video_mode.height;info.h.biPlanes=1;
    info.h.biBitCount=(WORD)video_mode.bpp;info.h.biCompression=BI_BITFIELDS;
    if(video_mode.bpp==16){info.mask[0]=0xf800;info.mask[1]=0x7e0;info.mask[2]=0x1f;}else{info.mask[0]=0xff0000;info.mask[1]=0xff00;info.mask[2]=0xff;}
    SetStretchBltMode(dc,HALFTONE);
    StretchDIBits(dc,0,0,r.right,r.bottom,0,0,video_mode.width,video_mode.height,video_buffer,(BITMAPINFO *)&info,DIB_RGB_COLORS,SRCCOPY);
}
/* ---- window, on its own thread so loading never makes it unresponsive ---- */
static int window_hidden,mouse_held,window_full;static WINDOWPLACEMENT window_place={sizeof(WINDOWPLACEMENT)};
static HANDLE window_ready;
static void mouse_hold(int hold)
{
    RECT r;
    if(hold==mouse_held)return;
    mouse_held=hold;host_pad_pointer_reset();
    if(hold){GetClientRect(host_window,&r);MapWindowPoints(host_window,NULL,(POINT *)&r,2);ClipCursor(&r);while(ShowCursor(FALSE)>=0){}}
    else {ClipCursor(NULL);while(ShowCursor(TRUE)<0){}}
}
static void window_toggle_full(void)
{
    LONG style=GetWindowLongA(host_window,GWL_STYLE);
    if(!window_full) {
        MONITORINFO m={sizeof(m)};GetWindowPlacement(host_window,&window_place);
        GetMonitorInfoA(MonitorFromWindow(host_window,MONITOR_DEFAULTTONEAREST),&m);
        SetWindowLongA(host_window,GWL_STYLE,style&~WS_OVERLAPPEDWINDOW);
        SetWindowPos(host_window,HWND_TOP,m.rcMonitor.left,m.rcMonitor.top,m.rcMonitor.right-m.rcMonitor.left,m.rcMonitor.bottom-m.rcMonitor.top,SWP_FRAMECHANGED|SWP_NOOWNERZORDER);
    } else {
        SetWindowLongA(host_window,GWL_STYLE,style|WS_OVERLAPPEDWINDOW);SetWindowPlacement(host_window,&window_place);
        SetWindowPos(host_window,NULL,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOOWNERZORDER);
    }
    window_full=!window_full;mouse_hold(0);
}
/* A way out that needs nothing from Windows: a remote-control program keeps
 * Alt+Tab for its own computer. Play is left paused. */
static void window_leave(void)
{
    int playing=host_pad_wants_mouse();
    mouse_hold(0);ShowWindow(host_window,SW_MINIMIZE);
    if(playing){host_pad_key('P',1);host_pad_key('P',0);}
}
static void mouse_raw(const RAWMOUSE *r)
{
    static int noted;int absolute=(r->usFlags&MOUSE_MOVE_ABSOLUTE)!=0;
    if(!(noted&(1<<absolute))){noted|=1<<absolute;host_log("Mouse reports %s",absolute?"positions (remote control or tablet)":"movement");}
    if(absolute)host_pad_absolute(r->lLastX,r->lLastY,(r->usFlags&MOUSE_VIRTUAL_DESKTOP)!=0);
    else if(r->lLastX || r->lLastY)host_pad_mouse(r->lLastX,r->lLastY);
}
static LRESULT CALLBACK window_event(HWND w,UINT m,WPARAM a,LPARAM b)
{
    switch(m) {
    case WM_CLOSE:host_log("Window closed");ShowWindow(w,SW_HIDE);ExitProcess(0);
    case WM_PAINT:{PAINTSTRUCT p;HDC dc=BeginPaint(w,&p);if(host_cpu_picture)cpu_picture_paint(dc);EndPaint(w,&p);if(!host_cpu_picture)host_gpu_repaint();return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:InvalidateRect(w,NULL,FALSE);break;
    case WM_SETFOCUS:host_pad_focus(1);break;
    case WM_KILLFOCUS:host_pad_focus(0);mouse_hold(0);break;
    case WM_TIMER:
        mouse_hold(GetForegroundWindow()==w && !IsIconic(w) && host_pad_wants_mouse() && GetAsyncKeyState(VK_MENU)>=0);
        if(host_cpu_picture)InvalidateRect(w,NULL,FALSE);
        return 0;
    case WM_SYSKEYDOWN:if(a==VK_RETURN){if(!(b&(1<<30)))window_toggle_full();return 0;}if(a==VK_F4)break;if(a==VK_TAB || a==VK_F10){window_leave();return 0;}/* fall through */
    case WM_KEYDOWN:if(!(b&(1<<30)))host_pad_key((uint32_t)a,1);return 0;
    case WM_SYSKEYUP:case WM_KEYUP:host_pad_key((uint32_t)a,0);return 0;
    case WM_SYSCHAR:return 0; /* no menu beep for Alt combinations */
    case WM_LBUTTONDOWN:case WM_LBUTTONUP:host_pad_button(0,m==WM_LBUTTONDOWN);return 0;
    case WM_RBUTTONDOWN:case WM_RBUTTONUP:host_pad_button(1,m==WM_RBUTTONDOWN);return 0;
    case WM_MBUTTONDOWN:case WM_MBUTTONUP:host_pad_button(2,m==WM_MBUTTONDOWN);return 0;
    case WM_MOUSEWHEEL:host_pad_wheel(GET_WHEEL_DELTA_WPARAM(a)/WHEEL_DELTA);return 0;
    case WM_INPUT:{RAWINPUT r;UINT n=sizeof(r);
        if(mouse_held && GetRawInputData((HRAWINPUT)b,RID_INPUT,&r,&n,sizeof(RAWINPUTHEADER))!=(UINT)-1 &&
           r.header.dwType==RIM_TYPEMOUSE)mouse_raw(&r.data.mouse);
        break;}
    }
    return DefWindowProcA(w,m,a,b);
}
static DWORD WINAPI window_run(LPVOID context)
{
    WNDCLASSA c={0};MSG m;RECT r={0,0,1280,720};RAWINPUTDEVICE d={1,2,0,NULL};(void)context;
    c.lpfnWndProc=window_event;c.hInstance=GetModuleHandleA(NULL);c.lpszClassName="OpenRedFaction";
    c.hCursor=LoadCursorA(NULL,(LPCSTR)IDC_ARROW);c.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassA(&c);AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
    host_window=CreateWindowA(c.lpszClassName,"OpenRedFaction (PC test build)",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
        r.right-r.left,r.bottom-r.top,NULL,NULL,c.hInstance,NULL);
    d.hwndTarget=host_window;
    if(!window_hidden && !host_window_test && !RegisterRawInputDevices(&d,1,sizeof(d)))host_log("Mouse not available, error %lu",GetLastError());
    SetTimer(host_window,1,50,NULL);
    if(host_window_test)SetWindowPos(host_window,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    else if(!window_hidden)ShowWindow(host_window,SW_SHOW);
    SetEvent(window_ready);
    while(GetMessageA(&m,NULL,0,0)>0){TranslateMessage(&m);DispatchMessageA(&m);}
    return 0;
}
/* ---- entry ---- */
int rf_game_main(void); /* main() of src/platform/xbox/main.c */
static LONG WINAPI crash_note(EXCEPTION_POINTERS *e)
{
    host_log("CRASH: code %08lx at %p (program base %p), address %08lx",e->ExceptionRecord->ExceptionCode,e->ExceptionRecord->ExceptionAddress,
        (void *)GetModuleHandleA(NULL),e->ExceptionRecord->NumberParameters>1?(unsigned long)e->ExceptionRecord->ExceptionInformation[1]:0ul);
    {DWORD *f=(DWORD *)e->ContextRecord->Ebp;int i;
     for(i=0;i<16 && f && !IsBadReadPtr(f,8);i++){host_log("  from %08lx",f[1]);f=(DWORD *)f[0];}}
    return EXCEPTION_CONTINUE_SEARCH;
}
static DWORD WINAPI game_run(LPVOID context){(void)context;return (DWORD)rf_game_main();}
/* The console returns to its dashboard here; the PC build simply ends. */
void rf_xbox_igr_reset(void){host_log("Game reset");ExitProcess(0);}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR command,int show)
{
    LARGE_INTEGER f,n;char path[MAX_PATH],*slash;int i;(void)instance;(void)previous;(void)command;(void)show;
    QueryPerformanceFrequency(&f);QueryPerformanceCounter(&n);clock_scale=1.0/(double)f.QuadPart;clock_start=n.QuadPart;
    InitializeCriticalSection(&log_lock);InitializeCriticalSection(&irql_lock);InitializeCriticalSection(&memory_lock);
    SetProcessDPIAware();timeBeginPeriod(1);
    GetModuleFileNameA(NULL,host_root,sizeof(host_root));slash=strrchr(host_root,'\\');if(slash)*slash=0;
    for(i=1;i<__argc;i++) {
        if(!strcmp(__argv[i],"--hidden"))window_hidden=1;
        else if(!strcmp(__argv[i],"--root") && i+1<__argc)snprintf(host_root,sizeof(host_root),"%s",__argv[++i]);
        else if(!strcmp(__argv[i],"--shots") && i+3<__argc){snprintf(host_shot_folder,sizeof(host_shot_folder),"%s",__argv[++i]);
            host_shot_every=(uint32_t)atoi(__argv[++i]);host_shot_limit=(uint32_t)atoi(__argv[++i]);}
        else if(!strcmp(__argv[i],"--behind"))host_window_test=1; /* shown behind everything, never activated */
        else if(!strcmp(__argv[i],"--sound") && i+1<__argc)snprintf(host_sound_file,sizeof(host_sound_file),"%s",__argv[++i]);
        else if(!strcmp(__argv[i],"--difficulty") && i+1<__argc){extern int rf_scene_session_set_difficulty(uint32_t);rf_scene_session_set_difficulty((uint32_t)atoi(__argv[++i]));}
        else if(!strcmp(__argv[i],"--trace")){extern uint32_t rf_scene_combat_trace;rf_scene_combat_trace=1;}
        else if(!strcmp(__argv[i],"--keys") && i+1<__argc)host_pad_script(__argv[++i]);
    }
    snprintf(path,sizeof(path),"%s\\openredfaction.log",host_root);
    if(!freopen(path,"w",stdout))freopen("NUL","w",stdout);
    snprintf(path,sizeof(path),"%s\\saves",host_root);_mkdir(path);
    host_log("OpenRedFaction PC, game folder %s",host_root);
    SetUnhandledExceptionFilter(crash_note);
    if(!memory_open()){MessageBoxA(NULL,"Could not reserve the game's memory range.","OpenRedFaction",MB_OK|MB_ICONERROR);return 1;}
    XVideoSetMode(640,480,32,0);
    window_ready=CreateEventA(NULL,FALSE,FALSE,NULL);
    CloseHandle(CreateThread(NULL,0,window_run,NULL,0,NULL));WaitForSingleObject(window_ready,INFINITE);
    snprintf(path,sizeof(path),"%s\\tables.vpp",host_root);
    if(GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES)debugPrint("Game files are missing from\n%s",host_root);
    WaitForSingleObject(CreateThread(NULL,8u<<20,game_run,NULL,STACK_SIZE_PARAM_IS_A_RESERVATION,NULL),INFINITE);
    return 0;
}
