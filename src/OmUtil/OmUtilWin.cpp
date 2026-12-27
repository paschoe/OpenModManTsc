/*
  This file is part of Open Mod Manager.

  Open Mod Manager is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  Open Mod Manager is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with Open Mod Manager. If not, see <http://www.gnu.org/licenses/>.
*/
#include "OmBase.h"           //< string, vector, Om_alloc, OM_MAX_PATH, etc.
#include "OmBaseWin.h"        //< WinAPI
#include "OmUtilWin.h"        //< public Win32 utility declarations

/// \brief Loaded shell large icons
///
/// Array of loaded shell large icons
///
static HICON __shell_large_icon[100] = {nullptr};

/// \brief Loaded shell small icons
///
/// Array of loaded shell small icons
///
static HICON __shell_small_icon[100] = {nullptr};

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HICON Om_getShellIcon(unsigned id, bool large)
{
  if(large) {
    if(__shell_large_icon[id])
      return __shell_large_icon[id];
  } else {
    if(__shell_small_icon[id])
      return __shell_small_icon[id];
  }

  SHSTOCKICONINFO sIi = {};
  sIi.cbSize = sizeof(SHSTOCKICONINFO);

  SHGetStockIconInfo(static_cast<SHSTOCKICONID>(id),
                    (large) ? SHGSI_ICON|SHGSI_LARGEICON : SHGSI_ICON|SHGSI_SMALLICON,
                    &sIi);

  if(large) {
    __shell_large_icon[id] = sIi.hIcon;
  } else {
    __shell_small_icon[id] = sIi.hIcon;
  }

  return sIi.hIcon;
}


///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HBITMAP Om_loadShellBitmap(unsigned id, bool large)
{
  SHSTOCKICONINFO sIi = {};
  sIi.cbSize = sizeof(SHSTOCKICONINFO);

  SHGetStockIconInfo(static_cast<SHSTOCKICONID>(id),
                    (large) ? SHGSI_ICON|SHGSI_LARGEICON : SHGSI_ICON|SHGSI_SMALLICON,
                    &sIi);

  ICONINFO iCi = {};
  GetIconInfo(sIi.hIcon, &iCi);
  HBITMAP result = static_cast<HBITMAP>(CopyImage(iCi.hbmColor, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION|LR_COPYDELETEORG));
  DestroyIcon(sIi.hIcon);

  return result;
}

/// \brief Loaded internal image
///
/// Array of loaded internal resource image.
///
static HBITMAP __internal_bmp[200] = {nullptr};


/// Base index for image resource
///
#define RES_IDB_BASE   800

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HBITMAP Om_getResImage(unsigned id, HINSTANCE hins)
{
  unsigned db_id = id - RES_IDB_BASE;

  if(__internal_bmp[db_id] == nullptr) {
    HINSTANCE hInstance = hins ? hins : GetModuleHandle(nullptr);
    HBITMAP hBm = static_cast<HBITMAP>(LoadImageW(hInstance,MAKEINTRESOURCEW(id),IMAGE_BITMAP,0,0,LR_CREATEDIBSECTION));
    __internal_bmp[db_id] = hBm;
  }

  return __internal_bmp[db_id];
}


/// \brief Loaded internal image
///
/// Array of loaded internal resource image.
///
static HBITMAP __internal_pabmp[200] = {nullptr};


/// Base index for image resource
///
#define RES_IDB_BASE   800

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HBITMAP Om_getResImagePremult(unsigned id, HINSTANCE hins)
{
  unsigned db_id = id - RES_IDB_BASE;
  if(__internal_pabmp[db_id] == nullptr) {

    HINSTANCE hInstance = hins ? hins : GetModuleHandle(nullptr);
    HBITMAP hBm = static_cast<HBITMAP>(LoadImageW(hInstance,MAKEINTRESOURCEW(id),IMAGE_BITMAP,0,0,LR_CREATEDIBSECTION));

    // convert pixel data to premultiplied alpha
    HDC hDc = CreateCompatibleDC(nullptr);
    BITMAPINFO BmInfo = {}; BmInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);

    // get Bitmap RGB Info
    GetDIBits(hDc, hBm, 0, 0, nullptr, &BmInfo, DIB_RGB_COLORS);

    // treat only 32 bpp images
    if(BmInfo.bmiHeader.biBitCount == 32) {

      // get Bitmap object
      BITMAP Bm;
      GetObject(hBm, sizeof(Bm), &Bm);

      // get pointer to pixel data
      uint8_t* data = reinterpret_cast<uint8_t*>(Bm.bmBits);

      // Convert to premultiplied alpha
      for(size_t i = 0; i < BmInfo.bmiHeader.biSizeImage; i += 4) {
        float alpha = data[i+3] / 255.0f;
        data[i+0] *= alpha;
        data[i+1] *= alpha;
        data[i+2] *= alpha;
      }

    }

    ReleaseDC(nullptr, hDc);

    __internal_pabmp[db_id] = hBm;
  }

  return __internal_pabmp[db_id];
}

/// \brief Loaded internal icon
///
/// Array of loaded internal resource icon.
///
static HICON __internal_ico[100][3] = {nullptr};

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HICON Om_getResIcon(unsigned id, unsigned size, HINSTANCE hins)
{
  unsigned db_id = id - RES_IDB_BASE;

  unsigned w = (size == 0) ? 16 : (size == 1) ? 24 : 32;

  if(__internal_ico[db_id][size] == nullptr) {
    HINSTANCE hInstance = hins ? hins : GetModuleHandle(nullptr);
    HICON hIc = static_cast<HICON>(LoadImage(hInstance,MAKEINTRESOURCE(id),IMAGE_ICON,w,w,0));
    __internal_ico[db_id][size] = hIc;
  }

  return __internal_ico[db_id][size];
}


/// \brief Loaded internal icon
///
/// Array of loaded internal resource icon.
///
static HBITMAP __internal_paico[100][3] = {nullptr};


///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HBITMAP Om_getResIconPremult(unsigned id, unsigned size, HINSTANCE hins)
{
  unsigned db_id = id - RES_IDB_BASE;

  unsigned w = (size == 0) ? 16 : (size == 1) ? 24 : 32;

  if(__internal_paico[db_id][size] == nullptr) {
    HINSTANCE hInstance = hins ? hins : GetModuleHandle(nullptr);
    HICON hIc = static_cast<HICON>(LoadImage(hInstance,MAKEINTRESOURCE(id),IMAGE_ICON,w,w,0));

    ICONINFO IconInfo;
    GetIconInfo(hIc, &IconInfo);

    HBITMAP hBm = (HBITMAP)CopyImage(IconInfo.hbmColor, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);

    // convert pixel data to premultiplied alpha
    HDC hDc = CreateCompatibleDC(nullptr);
    BITMAPINFO BmInfo = {}; BmInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);

    // get Bitmap RGB Info
    GetDIBits(hDc, hBm, 0, 0, nullptr, &BmInfo, DIB_RGB_COLORS);

    // treat only 32 bpp images
    if(BmInfo.bmiHeader.biBitCount == 32) {

      // get Bitmap object
      BITMAP Bm;
      GetObject(hBm, sizeof(Bm), &Bm);

      // get pointer to pixel data
      uint8_t* data = reinterpret_cast<uint8_t*>(Bm.bmBits);

      // Convert to premultiplied alpha
      for(size_t i = 0; i < BmInfo.bmiHeader.biSizeImage; i += 4) {
        float alpha = data[i+3] / 255.0f;
        data[i+0] *= alpha;
        data[i+1] *= alpha;
        data[i+2] *= alpha;
      }

    }

    DeleteObject(hIc);

    ReleaseDC(nullptr, hDc);

    __internal_paico[db_id][size] = hBm;
  }

  return __internal_paico[db_id][size];
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HFONT Om_createFont(unsigned pt, unsigned weight, const wchar_t* name)
{
  return CreateFontW( pt, 0, 0, 0, weight,
                      false, false, false,
                      ANSI_CHARSET,
                      OUT_TT_PRECIS, 0, CLEARTYPE_QUALITY, 0,
                      name);
}

#pragma pack( push )
#pragma pack( 2 )
typedef struct
{
   BYTE   bWidth;               // Width, in pixels, of the image
   BYTE   bHeight;              // Height, in pixels, of the image
   BYTE   bColorCount;          // Number of colors in image (0 if >=8bpp)
   BYTE   bReserved;            // Reserved
   WORD   wPlanes;              // Color Planes
   WORD   wBitCount;            // Bits per pixel
   DWORD   dwBytesInRes;         // how many bytes in this resource?
   WORD   nID;                  // the ID
} GRPICONDIRENTRY, *LPGRPICONDIRENTRY;
#pragma pack( pop )

#pragma pack( push )
#pragma pack( 2 )
typedef struct
{
   WORD            idReserved;   // Reserved (must be 0)
   WORD            idType;       // Resource type (1 for icons)
   WORD            idCount;      // How many images?
   GRPICONDIRENTRY   idEntries[1]; // The entries for each image
} GRPICONDIR, *LPGRPICONDIR;
#pragma pack( pop )
/*
#include <list>

typedef std::list<ICONDIRENTRY> IconDirectory;

IconDirectory GetIconDirectory( HMODULE hMod, WORD Id )
{
    HRSRC hRsrc = FindResource(hMod, MAKEINTRESOURCE(Id), RT_GROUP_ICON);
    HGLOBAL hGlobal = LoadResource(hMod, hRsrc);
    ICONDIR* lpGrpIconDir = (ICONDIR*)LockResource(hGlobal);

    IconDirectory dir;
    for ( size_t i = 0; i < lpGrpIconDir->idCount; ++i ) {
        dir.push_back( lpGrpIconDir->idEntries[i] );
    }
    return dir;
}

HICON LoadSpecificIcon( HMODULE hMod, WORD Id )
{
    HRSRC hRsrc = FindResource( hMod, MAKEINTRESOURCE( Id ), RT_ICON );
    HGLOBAL hGlobal = LoadResource( hMod, hRsrc );
    BYTE* lpData = (BYTE*)LockResource( hGlobal );
    DWORD dwSize = SizeofResource( hMod, hRsrc );

    HICON hIcon = CreateIconFromResourceEx( lpData, dwSize, TRUE, 0x00030000,
                                            0, 0, LR_DEFAULTCOLOR );
    return hIcon;
}

void PrintIconDirEntry( const ICONDIRENTRY& DirEntry ) {
    _wprintf_p( L"ID: %04d; width=%02d; height=%02d; bpp=%02d\n",
                DirEntry.nID,
                DirEntry.bWidth, DirEntry.bHeight, DirEntry.wBitCount );
}

void PrintIconInfo( HICON hIcon ) {
    ICONINFO ii = {};
    GetIconInfo( hIcon, &ii );
    _wprintf_p( L"xHotspot=%02d; yHotspot=%02d\n", ii.xHotspot, ii.yHotspot );
}

typedef std::list<ICONDIRENTRY>::const_iterator IconDirectoryCIt;


void Om_getAppIconInfos(const OmWString& path, int16_t res_id)
{
  HMODULE hMod = LoadLibraryExW( path.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE );

  IconDirectory dir = GetIconDirectory( hMod, res_id );

  for(IconDirectoryCIt it = dir.begin(); it != dir.end(); ++it ) {
    PrintIconDirEntry( *it );
    HICON hIcon = LoadSpecificIcon( hMod, it->nID );
    PrintIconInfo( hIcon );
    DestroyIcon( hIcon );
  }
}
*/
static uint64_t __Enumresname_type = 0;
static uint64_t __Enumresname_id = 0;
static wchar_t  __Enumresname_name[OM_MAX_ITEM];

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
BOOL WINAPI Enumresnameprocw(HMODULE hModule, LPCWSTR lpType, LPWSTR lpName, LONG_PTR lParam)
{
  OM_UNUSED(hModule); OM_UNUSED(lParam);

  __Enumresname_type = reinterpret_cast<int64_t>(lpType);
  __Enumresname_id = reinterpret_cast<int64_t>(lpName);

  if(!IS_INTRESOURCE(lpName)) {
    wcscpy(__Enumresname_name, lpName);
  }

  return false;
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
HBITMAP Om_getAppIconImage(const OmWString& path, int32_t size)
{
  HMODULE hMod = LoadLibraryExW( path.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE );

  __Enumresname_id = 0;
  __Enumresname_type = 0;
  __Enumresname_name[0] = 0;

  EnumResourceNamesW(hMod, (LPCWSTR)RT_GROUP_ICON, Enumresnameprocw, 0);

  if(__Enumresname_type) {

    HRSRC hRsrc;
    HGLOBAL hGlobal;

    if(IS_INTRESOURCE(__Enumresname_id)) {
      hRsrc = FindResourceW(hMod, MAKEINTRESOURCEW(__Enumresname_id), (LPCWSTR)RT_GROUP_ICON);
    } else {
      hRsrc = FindResourceW(hMod, __Enumresname_name, (LPCWSTR)RT_GROUP_ICON);
    }

    hGlobal = LoadResource(hMod, hRsrc);
    GRPICONDIR* GrpIconDir = static_cast<GRPICONDIR*>(LockResource(hGlobal));

    // select icon with the size closest to the requested size
    WORD s = 0;

    for(size_t i = 1; i < GrpIconDir->idCount; ++i) {

      int32_t s_with = GrpIconDir->idEntries[s].bWidth;
      int32_t i_with = GrpIconDir->idEntries[i].bWidth;

      if(abs(size - s_with) > abs(size - i_with))
        s = i;
    }

    hRsrc = FindResource(hMod, MAKEINTRESOURCE(GrpIconDir->idEntries[s].nID), RT_ICON);
    hGlobal = LoadResource(hMod, hRsrc);
    BYTE* lpData = (BYTE*)LockResource(hGlobal);
    DWORD dwSize = SizeofResource(hMod, hRsrc);

    HICON hIcon = CreateIconFromResourceEx(lpData,dwSize,true,0x00030000,0,0,LR_DEFAULTCOLOR);

    ICONINFO IconInfo;
    GetIconInfo(hIcon, &IconInfo);

    HBITMAP hBmp = (HBITMAP)CopyImage(IconInfo.hbmColor, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);

    return hBmp;
  }

  return nullptr;
}
