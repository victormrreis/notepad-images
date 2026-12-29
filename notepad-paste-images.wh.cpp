// ==WindhawkMod==
// @id              notepad-paste-images
// @name            Imagens no Bloco de Notas
// @description     Cole imagens e GIFs animados, mova e ajuste o texto ao redor.
// @version         1.5.1
// @author          Codex
// @include         notepad.exe
// @architecture    x86-64
// @compilerOptions -lcomctl32 -lgdiplus -lgdi32 -lshell32 -lole32 -luuid -lshlwapi -ldwmapi -lcomdlg32 -lcrypt32 -lwinhttp
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Imagens no Bloco de Notas

Use **Win+Shift+S** para recortar a tela e **Ctrl+V** para colar no editor.
Para animar um GIF, copie o arquivo no Explorador e cole com **Ctrl+V**
ou pressione **Ctrl+Alt+G** para escolher um arquivo local de até 32 MiB.
No navegador, clique com o botão direito no GIF e escolha **Copiar imagem**.
Cole com **Ctrl+V**. Se o navegador enviar uma prévia e a origem HTTPS do GIF,
escolha **Sim** para baixar a animação ou **Não** para colar a prévia.
Se só houver um quadro sem a origem, salve o GIF e use **Ctrl+Alt+G**.
Também é possível colar um endereço HTTPS direto com extensão .gif.
Links de páginas continuam como texto. **Ctrl+Shift+V** cola só o endereço.
O botão direito permite pausar, continuar ou reiniciar a animação.

Clique com o **botão direito** na imagem ou use o ícone de layout no canto
superior direito. Com a imagem selecionada, **Shift+F10** também abre o menu.

* **Acima e abaixo** reserva uma faixa só para a imagem. É o padrão ao colar.
* **Quadrado · posição livre** permite arrastar a imagem sem cobrir as
  palavras. O texto passa pela esquerda e pela direita na mesma linha.
  Perto de uma margem, ele usa o lado com espaço. Se necessário, diminua
  a imagem com a alça azul para abrir espaço dos dois lados. O contorno
  usa o trecho de texto disponível entre imagens, sem atravessar outro bloco.
* **Texto à direita** e **Texto à esquerda** distribuem o texto seguinte
  pela lateral disponível. O restante continua abaixo. Clique nas palavras
  para editar. Em uma janela muito estreita o texto fica abaixo.
* **Em frente ao texto** permite mover livremente, inclusive por cima do texto.

Arraste para mudar de posição. Nas opções de alinhamento fixo, a imagem
se encaixa entre os parágrafos. A roda do mouse permite rolar durante o arraste.
Clique na imagem e arraste o quadradinho azul no canto inferior direito.
A proporção é mantida. Solte para aplicar ou pressione **Esc** para cancelar.
Salve a nota para lembrar o layout, a posição e o tamanho de cada imagem.
O arquivo original fica intacto.

Clique na imagem para selecionar o bloco. Use **Delete** para tirar a
referência da nota, **Ctrl+Z** para desfazer ou clique duas vezes para abrir o arquivo.
**Ctrl+Shift+V** continua disponível para colar texto simples.

O arquivo de texto guarda o nome do PNG ou GIF, o tamanho escolhido e a posição.
Mantenha esses blocos intactos. Guarde também a pasta **Imagens\Notepad Images**
ao fazer backup. A pasta Imagens pode estar sincronizada com o OneDrive.
Desfazer, remover o bloco e desativar o mod preservam os arquivos de imagem.
Use texto simples. Impressão, outros editores e a visualização Markdown
podem mostrar apenas as referências.
*/
// ==/WindhawkModReadme==

#include <windhawk_utils.h>
#include <richedit.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <commdlg.h>
#include <wincrypt.h>
#include <winhttp.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include <thread>

namespace {
using std::wstring;
using std::wstring_view;
using BitmapPtr = std::unique_ptr<Gdiplus::Bitmap>;
constexpr wchar_t kProp[] = L"NotepadPasteImages.1." WH_MOD_ID;
constexpr wchar_t kTileProp[] = L"NotepadPasteImages.Tile." WH_MOD_ID;
constexpr wchar_t kPrefix[] = L"npimg-";
constexpr int kNameLen = 6 + 32 + 3 + 4;  // npimg-<32 hex digits>-NN.png or .gif
constexpr int kMaxRows = 18;
constexpr int kResizeRows = 256;
constexpr int kMaxWidth = 8192;
constexpr int kMaxOffset = 16000000;
constexpr int kRange = kNameLen + 64 + 2*kResizeRows;
constexpr CLSID kPngEncoder = {0x557cf406,0x1a04,0x11d3,
                              {0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
std::atomic<bool> stopping{false};
ULONG_PTR gdiToken;
UINT pngFormat, startMsg, refreshMsg, stopMsg;
UINT gifFormats[4]{}, htmlFormat;
UINT imageUrlW, imageUrlA, mozUrl, mozUrlData, uriList;
constexpr size_t kGifLimit = 32u*1024*1024;
constexpr UINT_PTR kGifTimer = 2;
wstring folder;

bool GoodSize(UINT w, UINT h) {
    return w && h && w <= 16384 && h <= 16384 &&
           uint64_t(w) * h <= 40'000'000;
}

// Limit every lookup to files named by the mod. Never resolve a path or URL
// from an arbitrary text file. NN is the number of reserved text rows.
int Rows(wstring_view name) {
    if (name.size() != kNameLen || !name.starts_with(kPrefix) ||
        (!name.ends_with(L".png") && !name.ends_with(L".gif")) || name[38] != L'-') return 0;
    for (auto c : name.substr(6, 32))
        if (!(c >= L'0' && c <= L'9') && !(c >= L'a' && c <= L'f')) return 0;
    if (name[39] < L'0' || name[39] > L'1' ||
        name[40] < L'0' || name[40] > L'9') return 0;
    int n = (name[39]-L'0') * 10 + name[40]-L'0';
    return (n >= 3 && n <= kMaxRows) ? n : 0;
}

wstring MakeName(int rows,bool gif=false) {
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid))) return {};
    wchar_t buf[40]{};
    if (!StringFromGUID2(guid, buf, 40)) return {};
    wstring name = kPrefix;
    for (wchar_t c : buf) {
        if (c >= L'A' && c <= L'F') c += L'a'-L'A';
        if ((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f'))
            name += c;
    }
    name += L'-';
    name += wchar_t(L'0' + rows / 10);
    name += wchar_t(L'0' + rows % 10);
    return name + (gif ? L".gif" : L".png");
}

void InitFormats() {
    pngFormat=RegisterClipboardFormatW(L"PNG");
    gifFormats[0]=RegisterClipboardFormatW(L"GIF");
    gifFormats[1]=RegisterClipboardFormatW(L"image/gif");
    gifFormats[2]=RegisterClipboardFormatW(L"GIF89a");
    gifFormats[3]=RegisterClipboardFormatW(L"GIF87a");
    htmlFormat=RegisterClipboardFormatW(L"HTML Format");
    imageUrlW=RegisterClipboardFormatW(L"UniformResourceLocatorW");
    imageUrlA=RegisterClipboardFormatW(L"UniformResourceLocator");
    mozUrl=RegisterClipboardFormatW(L"text/x-moz-url");
    mozUrlData=RegisterClipboardFormatW(L"text/x-moz-url-data");
    uriList=RegisterClipboardFormatW(L"text/uri-list");
}

using Bytes=std::vector<BYTE>;
struct ReleaseStream { void operator()(IStream* s) const { s->Release(); } };
struct CloseFile { void operator()(void* f) const { if (f!=INVALID_HANDLE_VALUE) CloseHandle(f); } };
using LocalFile=std::unique_ptr<void,CloseFile>;

struct Gif {
    // This stream must outlive the GDI+ image. Frames are decoded on demand.
    std::unique_ptr<IStream,ReleaseStream> stream;
    std::vector<UINT> delays;
    UINT index=0, repeats=0, completed=0;
    bool infinite=false, paused=false, finished=false;
    bool animated() const { return delays.size()>1; }
    bool playing() const { return animated() && !paused && !finished; }
};

bool GifHeader(const BYTE* p,size_t n) {
    return n>=14 && n<=kGifLimit && (!memcmp(p,"GIF87a",6) || !memcmp(p,"GIF89a",6));
}

// Read timing and loop instructions without decompressing the frames.
// The Windows GIF decoder handles palettes, transparency and frame disposal.
bool GifMetadata(const Bytes& bytes,Gif& gif) {
    const auto p=bytes.data();
    size_t n=bytes.size();
    if (!GifHeader(p,n)) return false;
    auto word=[&](size_t i)->UINT {return p[i] | UINT(p[i+1])<<8;};
    UINT w=word(6),h=word(8);
    if (!GoodSize(w,h) || uint64_t(w)*h>10000000) return false;
    auto palette=[](BYTE b)->size_t {return b&128 ? size_t(6)<<(b&7) : 0;};
    size_t at=13+palette(p[10]);
    UINT delay=100;
    while (at<n) {
        BYTE id=p[at++];
        if (id==0x3B) return !gif.delays.empty();
        if (id==0x21) {
            if (at>=n) return false;
            BYTE kind=p[at++];
            if (kind==0xF9 && at+6<=n && p[at]==4) {
                UINT ms=word(at+2)*10;
                delay=ms<20 ? 100 : ms;
            } else if (kind==0xFF && at+16<=n && p[at]==11 &&
                     (!memcmp(p+at+1,"NETSCAPE2.0",11) || !memcmp(p+at+1,"ANIMEXTS1.0",11)) &&
                     p[at+12]==3 && p[at+13]==1) {
                gif.repeats=word(at+14);
                gif.infinite=gif.repeats==0;
            }
        } else if (id==0x2C) {
            if (at+9>n || !word(at+4) || !word(at+6) || word(at)+word(at+4)>w ||
                word(at+2)+word(at+6)>h || gif.delays.size()>=4096) return false;
            at+=9+palette(p[at+8]);
            if (at>=n) return false;
            ++at; // LZW minimum code size
            gif.delays.push_back(delay);
            delay=100;
        } else return false;
        for (;;) {
            if (at>=n) return false;
            size_t chunk=p[at++];
            if (!chunk) break;
            if (chunk>n-at) return false;
            at+=chunk;
        }
    }
    return false;
}

BitmapPtr DecodeGif(const Bytes& bytes,Gif& gif) {
    if (!GifMetadata(bytes,gif)) return {};
    gif.stream.reset(SHCreateMemStream(bytes.data(),UINT(bytes.size())));
    if (!gif.stream) return {};
    BitmapPtr image(Gdiplus::Bitmap::FromStream(gif.stream.get(),FALSE));
    if (!image || image->GetLastStatus()!=Gdiplus::Ok ||
        !GoodSize(image->GetWidth(),image->GetHeight()) ||
        image->GetFrameCount(&Gdiplus::FrameDimensionTime)!=gif.delays.size()) return {};
    if (gif.animated() && image->SelectActiveFrame(&Gdiplus::FrameDimensionTime,0)!=Gdiplus::Ok)
        return {};
    return image;
}

Bytes ReadGifFile(const wstring& path) {
    if (path.size()<7 || path[1]!=L':' || path[2]!=L'\\' ||
        _wcsicmp(path.c_str()+path.size()-4,L".gif")!=0 || PathIsNetworkPathW(path.c_str()))
        return {};
    LocalFile file(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                               nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
    LARGE_INTEGER size{};
    if (file.get()==INVALID_HANDLE_VALUE || GetFileType(file.get())!=FILE_TYPE_DISK ||
        !GetFileSizeEx(file.get(),&size) || size.QuadPart<14 || size.QuadPart>LONGLONG(kGifLimit))
        return {};
    Bytes bytes(size_t(size.QuadPart));
    DWORD got=0;
    if (!ReadFile(file.get(),bytes.data(),DWORD(bytes.size()),&got,nullptr) || got!=bytes.size())
        return {};
    return bytes;
}

bool WriteGifFile(const wstring& path,const Bytes& bytes) {
    LocalFile file(CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL,nullptr));
    if (file.get()==INVALID_HANDLE_VALUE) return false;
    DWORD wrote=0;
    if (WriteFile(file.get(),bytes.data(),DWORD(bytes.size()),&wrote,nullptr) &&
        wrote==bytes.size()) return true;
    file.reset();
    DeleteFileW(path.c_str());
    return false;
}

struct ClipboardLock {
    HGLOBAL h;
    const BYTE* p;
    size_t size;
    explicit ClipboardLock(UINT format):h(GetClipboardData(format)),
        p(h ? static_cast<const BYTE*>(GlobalLock(h)) : nullptr),size(p ? GlobalSize(h) : 0) {}
    ~ClipboardLock() { if (p) GlobalUnlock(h); }
};

struct GifInput {
    Bytes bytes;
    wstring path,url;
    bool picture=false;
};

bool DirectGifUrl(const wstring& url,bool picture=false) {
    if (url.size()<13 || url.size()>8192 || _wcsnicmp(url.c_str(),L"https://",8) ||
        url.find_first_of(L" \t\r\n\\")!=wstring::npos) return false;
    size_t end=url.find_first_of(L"?#");
    if (end==wstring::npos) end=url.size();
    if (end>=13 && !_wcsnicmp(url.c_str()+end-4,L".gif",4)) return true;
    // Some image CDNs identify the format only in a query parameter.
    // A pasted text link alone must still end in .gif.
    if (!picture || end==url.size() || url[end]!=L'?') return false;
    wstring_view params(url);
    params.remove_prefix(end+1);
    params=params.substr(0,params.find(L'#'));
    while (!params.empty()) {
        size_t sep=params.find(L'&');
        auto item=params.substr(0,sep);
        for (wstring_view value:{L"format=gif",L"fm=gif",L"format=image%2Fgif"})
            if (item.size()==value.size() && !_wcsnicmp(item.data(),value.data(),item.size()))
                return true;
        if (sep==params.npos) break;
        params.remove_prefix(sep+1);
    }
    return false;
}

bool HasPicture() {
    return IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_DIB) ||
           IsClipboardFormatAvailable(CF_DIBV5) ||
           (pngFormat && IsClipboardFormatAvailable(pngFormat));
}

wstring Utf8Address(std::string_view s) {
    if (s.empty() || s.size()>8192 || s.find('\0')!=s.npos) return {};
    wstring out(s.size(),0);
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),
                              out.data(),int(out.size()));
    out.resize(n);
    return out;
}

// A browser may supply a bitmap plus a Windows URL bookmark, without text.
// Mozilla's URL format appends a title on a separate line.
wstring ClipboardAddress(UINT format) {
    if (!format || !IsClipboardFormatAvailable(format)) return {};
    ClipboardLock data(format);
    if (!data.p || data.size>32768) return {};
    wstring address;
    if (format==imageUrlA || format==uriList) {
        auto p=reinterpret_cast<const char*>(data.p);
        address=Utf8Address({p,strnlen(p,data.size)});
    } else {
        auto p=reinterpret_cast<const wchar_t*>(data.p);
        address.assign(p,wcsnlen(p,data.size/sizeof(wchar_t)));
    }
    if (format==mozUrl) address=address.substr(0,address.find_first_of(L"\r\n"));
    if (format==uriList) while (!address.empty() && (address.back()==L'\r' || address.back()==L'\n'))
        address.pop_back();
    return address;
}

// Read one <img> from the CF_HTML fragment. Skip quoted attributes as units
// so that alt text, data-src and a wrapping hyperlink cannot replace src.
std::string_view ImageSource(std::string_view html) {
    using View=std::string_view;
    constexpr View marker="<!--StartFragment-->",ws=" \t\n\r\f";
    auto first=html.find(marker);
    if (first!=html.npos) {
        html.remove_prefix(first+marker.size());
        html=html.substr(0,html.find("<!--EndFragment-->"));
    }
    View source;
    bool found=false;
    auto skip=[&](size_t& pos) {
        while (pos<html.size() && ws.find(html[pos])!=ws.npos) ++pos;
    };
    for (size_t pos=0;(pos=html.find('<',pos))!=html.npos;) {
        ++pos;
        if (html.size()-pos<4 || _strnicmp(html.data()+pos,"img",3) ||
            ws.find(html[pos+3])==ws.npos) continue;
        if (found) return {};
        found=true;
        pos+=3;
        for (;;) {
            skip(pos);
            if (pos>=html.size()) return {};
            if (html[pos]=='>') { ++pos; break; }
            if (html[pos]=='/') { ++pos; continue; }
            auto start=pos;
            pos=html.find_first_of(" \t\r\n\f=/>",pos);
            if (pos==html.npos || pos==start) return {};
            auto attr=html.substr(start,pos-start);
            skip(pos);
            if (pos>=html.size() || html[pos]!='=') continue;
            ++pos;
            skip(pos);
            if (pos>=html.size()) return {};
            char quote=html[pos];
            bool quoted=quote=='"' || quote=='\'';
            if (quoted) ++pos;
            size_t end=quoted ? html.find(quote,pos) : html.find_first_of(" \t\r\n\f>",pos);
            if (end==html.npos) return {};
            if (attr.size()==3 && !_strnicmp(attr.data(),"src",3)) {
                if (!source.empty()) return {};
                source=html.substr(pos,end-pos);
            }
            pos=end+quoted;
        }
    }
    return source;
}

void ReadImageHtml(GifInput& input,std::string_view html) {
    auto uri=ImageSource(html);
    constexpr std::string_view base="data:image/gif;base64,";
    if (uri.size()>base.size() && !_strnicmp(uri.data(),base.data(),base.size())) {
        uri.remove_prefix(base.size());
        DWORD count=0;
        if (CryptStringToBinaryA(uri.data(),DWORD(uri.size()),CRYPT_STRING_BASE64,
            nullptr,&count,nullptr,nullptr) && count<=kGifLimit && count>=14) {
            Bytes decoded(count);
            if (CryptStringToBinaryA(uri.data(),DWORD(uri.size()),CRYPT_STRING_BASE64,
                decoded.data(),&count,nullptr,nullptr) && GifHeader(decoded.data(),count)) {
                decoded.resize(count);
                input.bytes=std::move(decoded);
            }
        }
        return;
    }
    auto address=Utf8Address(uri);
    if (address.starts_with(L"//")) address.insert(0,L"https:");
    for (size_t pos=0;(pos=address.find(L'&',pos))!=wstring::npos;++pos) {
        for (wstring_view token:{L"&amp;",L"&#38;",L"&#x26;"})
            if (address.size()-pos>=token.size() &&
                !_wcsnicmp(address.data()+pos,token.data(),token.size())) {
                address.erase(pos+1,token.size()-1);
                break;
            }
    }
    if (DirectGifUrl(address,input.picture)) {
        input.url=std::move(address);
    } else if (input.picture && (uri.empty() || uri.starts_with("blob:") ||
                                 uri.starts_with("data:image/png"))) {
        // A bitmap copied from a standalone GIF can have only a CF_HTML
        // source header. Never use an article or a link surrounding the image.
        auto header=html.substr(0,std::min<size_t>(html.find('<'),16384));
        constexpr std::string_view key="\nSourceURL:";
        size_t at=header.find(key);
        if (at!=header.npos) {
            auto line=header.substr(at+key.size());
            auto origin=Utf8Address(line.substr(0,line.find_first_of("\r\n")));
            if (DirectGifUrl(origin)) input.url=std::move(origin);
        }
    }
}

// Only consider a single copied image. Never interpret arbitrary note text,
// an HTML page URL, or an Explorer shortcut as an image source.
GifInput ClipboardGif(HWND edit) {
    GifInput input;
    input.picture=HasPicture();
    bool available=input.picture || IsClipboardFormatAvailable(CF_HDROP) || IsClipboardFormatAvailable(htmlFormat) ||
                   IsClipboardFormatAvailable(CF_UNICODETEXT);
    for (auto f:gifFormats) if (f && IsClipboardFormatAvailable(f)) available=true;
    if (!available || !OpenClipboard(edit)) return {};
    struct Close { ~Close(){CloseClipboard();} } close;
    for (UINT f:gifFormats) if (f && IsClipboardFormatAvailable(f)) {
        ClipboardLock data(f);
        if (GifHeader(data.p,data.size)) {
            input.bytes.assign(data.p,data.p+data.size);
            return input;
        }
    }
    if (IsClipboardFormatAvailable(CF_HDROP)) {
        HDROP drop=static_cast<HDROP>(GetClipboardData(CF_HDROP));
        if (drop && DragQueryFileW(drop,0xFFFFFFFF,nullptr,0)==1) {
            UINT len=DragQueryFileW(drop,0,nullptr,0);
            if (len>=5 && len<32768) {
                wstring path(len+1,0);
                if (DragQueryFileW(drop,0,path.data(),len+1)==len &&
                    !_wcsicmp(path.c_str()+len-4,L".gif")) {
                    path.resize(len);
                    input.path=std::move(path);
                    return input;
                }
            }
        }
    }
    if (!input.picture && IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        // Keep a copied paragraph that happens to include an image as text.
        auto text=ClipboardAddress(CF_UNICODETEXT);
        if (DirectGifUrl(text)) input.url=std::move(text);
        return input;
    }
    if (htmlFormat && IsClipboardFormatAvailable(htmlFormat)) {
        ClipboardLock data(htmlFormat);
        if (data.p && data.size<=46u*1024*1024) {
            auto html=reinterpret_cast<const char*>(data.p);
            ReadImageHtml(input,{html,strnlen(html,data.size)});
            if (!input.bytes.empty() || !input.url.empty()) return input;
        }
    }
    if (input.picture) {
        for (auto format:{imageUrlW,mozUrlData,mozUrl,imageUrlA,uriList}) {
            auto address=ClipboardAddress(format);
            if (DirectGifUrl(address,true)) {
                input.url=std::move(address);
                return input;
            }
        }
    }
    auto address=ClipboardAddress(CF_UNICODETEXT);
    if (DirectGifUrl(address,input.picture)) input.url=std::move(address);
    return input;
}

bool InitStorage() {
    PWSTR pictures = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Pictures, KF_FLAG_DONT_VERIFY,
                                    nullptr, &pictures))) return false;
    folder = pictures;
    CoTaskMemFree(pictures);
    folder += L"\\Notepad Images";
    InitFormats();
    return true;
}

// Copy the clipboard data before closing it. A GDI+ decoder needs its
// stream for its entire lifetime, so make an independent ARGB bitmap.
BitmapPtr FromPng(HGLOBAL data) {
    SIZE_T size = GlobalSize(data);
    if (size < 24 || size > 128*1024*1024) return {};
    const BYTE* p = static_cast<const BYTE*>(GlobalLock(data));
    if (!p) return {};
    auto be = [](const BYTE* b) {
        return (UINT(b[0])<<24) | (UINT(b[1])<<16) | (UINT(b[2])<<8) | b[3];
    };
    IStream* stream = nullptr;
    if (!memcmp(p, "\x89PNG\r\n\x1a\n", 8) && GoodSize(be(p+16),be(p+20)))
        stream = SHCreateMemStream(p, UINT(size));
    GlobalUnlock(data);
    if (!stream) return {};
    BitmapPtr result;
    {
        Gdiplus::Bitmap in(stream);
        if (in.GetLastStatus() == Gdiplus::Ok && GoodSize(in.GetWidth(), in.GetHeight()))
            result.reset(in.Clone(0, 0, INT(in.GetWidth()), INT(in.GetHeight()),
                                  PixelFormat32bppARGB));
    }
    stream->Release();
    return result;
}

BitmapPtr ReadPicture(HWND h) {
    if (!OpenClipboard(h)) return {};
    struct Close { ~Close() { CloseClipboard(); } } close;
    BitmapPtr image;
    if (pngFormat && IsClipboardFormatAvailable(pngFormat))
        image = FromPng(GetClipboardData(pngFormat));
    // Windows synthesizes CF_BITMAP for CF_DIB and CF_DIBV5.
    if (!image) {
        auto bm = static_cast<HBITMAP>(GetClipboardData(CF_BITMAP));
        BITMAP info{};
        if (bm && GetObjectW(bm, sizeof(info), &info) &&
            GoodSize(info.bmWidth, info.bmHeight))
            image.reset(Gdiplus::Bitmap::FromHBITMAP(bm, nullptr));
    }
    if (!image || image->GetLastStatus() != Gdiplus::Ok ||
        !GoodSize(image->GetWidth(),image->GetHeight())) return {};
    return image;
}

wstring ReadRange(HWND h, LONG first, LONG length) {
    if (first < 0 || length <= 0) return {};
    GETTEXTLENGTHEX size{GTL_NUMCHARS,1200};
    auto count = SendMessageW(h, EM_GETTEXTLENGTHEX, WPARAM(&size),0);
    if (count <= first || count > LONG_MAX) return {};
    length = std::min(length,LONG(count)-first);
    // Notepad's RichEditD2DPT converts CR to CRLF in EM_GETTEXTRANGE,
    // then truncates the result to the original character count. GT_RAWTEXT
    // gives one character per editing position, including the final CR.
    if (first+length <= 131072 && (first < 4096 || length >= 1024)) {
        wstring buffer(size_t(first+length)+1,L'\0');
        GETTEXTEX get{DWORD(buffer.size()*sizeof(wchar_t)),GT_RAWTEXT,1200,nullptr,nullptr};
        auto n = SendMessageW(h,EM_GETTEXTEX,WPARAM(&get),LPARAM(buffer.data()));
        if (n >= first+length) return buffer.substr(first,length);
    }
    // Further into a large document, fetch only the requested portion.
    // Restart each read at the number of actual character positions consumed.
    wstring text;
    text.reserve(length);
    wstring chunk(size_t(length)*2+4,L'\0');
    while (LONG(text.size()) < length) {
        LONG pos = first+LONG(text.size());
        LONG span = std::min<LONG>(LONG(count)-pos,2*(length-LONG(text.size()))+2);
        TEXTRANGEW tr{{pos,pos+span},chunk.data()};
        auto n = SendMessageW(h,EM_GETTEXTRANGE,0,LPARAM(&tr));
        if (n <= 0 || n > span) {
            if (span == 1) {
                auto lines = SendMessageW(h,EM_GETLINECOUNT,0,0);
                if (lines > 1 && SendMessageW(h,EM_LINEINDEX,lines-1,0) == count)
                    text += L'\r';
            }
            break;
        }
        for (LONG i=0; i<n && LONG(text.size())<length; ++i) {
            text += chunk[i];
            if (chunk[i] == L'\r' && i+1<n && chunk[i+1] == L'\n') ++i;
        }
    }
    return text;
}

CHARRANGE Selection(HWND h) {
    CHARRANGE r{};
    SendMessageW(h, EM_EXGETSEL, 0, LPARAM(&r));
    return r;
}

bool Position(HWND h, LONG index, POINTL& p) {
    p = {LONG_MIN,LONG_MIN};
    SendMessageW(h, EM_POSFROMCHAR, WPARAM(&p), index);
    return p.y != LONG_MIN;
}

bool Break(wchar_t c) { return c == L'\r' || c == L'\n'; }

enum class Wrap { Legacy, Above, Center, Right, TextRight, TextLeft, Square };
bool Side(Wrap mode) {
    return mode==Wrap::TextRight || mode==Wrap::TextLeft;
}

constexpr PCWSTR kModes[] = {L"",L"above",L"center",L"right",L"text-right",L"text-left",L"square"};

struct Block {
    LONG first, after;
    wstring name;
    int width = 0, rows = 0;  // logical pixels at 96 DPI, reserved lines
    bool floating = false;
    int x = 0, y = 0; // DIPs from the text margin and the reference paragraph
    Wrap wrap = Wrap::Legacy;
};

// A resize belongs to this occurrence in the text, not to the PNG.
// Keep old references valid and allow the same PNG to appear at two sizes.
wstring Marker(const Block& b) {
    wstring s = b.name;
    if (b.width) {
        s += L" [w=" + std::to_wstring(b.width) + L" rows=" + std::to_wstring(b.rows);
        if (!b.floating && b.wrap != Wrap::Legacy)
            s += wstring(L" layout=")+kModes[int(b.wrap)];
        if (b.floating || b.wrap==Wrap::Square)
            s += L" x=" + std::to_wstring(b.x) + L" y=" + std::to_wstring(b.y);
        s += L"]";
    }
    s.append(b.rows,L'\r');
    return s;
}

bool ReadSize(wstring_view text, size_t& end, Block& b) {
    auto literal = [&](wstring_view value) {
        if (!text.substr(end).starts_with(value)) return false;
        end += value.size();
        return true;
    };
    auto number = [&](int& out, int maximum) {
        out = 0;
        if (end == text.size() || text[end] == L'0') return false;
        while (end < text.size() && text[end] >= L'0' && text[end] <= L'9') {
            out = out*10 + text[end++]-L'0';
            if (out > maximum) return false;
        }
        return out > 0;
    };
    auto offset = [&](int& value, bool allowNegative) {
        bool neg = allowNegative && literal(L"-");
        if (!neg && literal(L"0")) { value = 0; return true; }
        if (!number(value,kMaxOffset)) return false;
        if (neg) value = -value;
        return true;
    };
    if (!literal(L" [w=") || !number(b.width,kMaxWidth) ||
        !literal(L" rows=") || !number(b.rows,kResizeRows)) return false;
    if (b.rows == 1) {
        b.floating = true;
        if (!literal(L" x=") || !offset(b.x,false) ||
            !literal(L" y=") || !offset(b.y,true)) return false;
    } else if (b.rows < 3) return false;
    else if (literal(L" layout=")) {
        for (int i=1;i<=int(Wrap::Square);++i)
            if (literal(kModes[i])) { b.wrap=Wrap(i); break; }
        if (b.wrap==Wrap::Legacy) return false;
        if (b.wrap==Wrap::Square && (!literal(L" x=") || !offset(b.x,false) ||
            !literal(L" y=") || !offset(b.y,true))) return false;
    }
    return literal(L"]");
}

// Only cover a complete paragraph plus the exact number of EMPTY rows.
// If a user edits inside the reserved area, reveal the ordinary text.
std::vector<Block> Blocks(HWND h, LONG from, LONG length) {
    auto text = ReadRange(h, from, length);
    std::vector<Block> blocks;
    size_t i = 0;
    while ((i = text.find(kPrefix, i)) != wstring::npos) {
        size_t start = i++;
        if (start ? !Break(text[start-1]) : from != 0) continue;
        auto name = wstring_view(text).substr(start,kNameLen);
        int rows = Rows(name);
        if (!rows) continue;
        size_t end = start + kNameLen;
        Block b{from+LONG(start),0,wstring(name),0,rows};
        if (end < text.size() && text[end] == L' ' && !ReadSize(text,end,b)) continue;
        int n = b.rows;
        while (n && end < text.size() && Break(text[end])) {
            if (text[end++] == L'\r' && end < text.size() && text[end] == L'\n') ++end;
            --n;
        }
        if (!n) {
            b.after = from+LONG(end);
            blocks.push_back(std::move(b));
            i = end;
        }
    }
    return blocks;
}

struct CloseHttp { void operator()(void* h) const { WinHttpCloseHandle(h); } };
using HttpHandle=std::unique_ptr<void,CloseHttp>;
struct GifRequest {
    wstring host,target;
    std::atomic<bool> done=false,cancel=false;
    Bytes result;
};

bool SplitGifUrl(const wstring& url,GifRequest& req,bool picture=false) {
    if (!DirectGifUrl(url,picture)) return false;
    size_t start=url.find(L'/',8);
    if (start==wstring::npos || start<=8 || start>261) return false;
    auto host=url.substr(8,start-8);
    if (host.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")
        !=wstring::npos || host.front()==L'.' || host.back()==L'.' ||
        host.find(L'.')==wstring::npos || host.find(L"..")!=wstring::npos ||
        !iswalpha(host[host.find_last_of(L'.')+1])) return false;
    for (auto& ch:host) ch=wchar_t(towlower(ch));
    if (host.ends_with(L".localhost") || host.ends_with(L".local") ||
        host.ends_with(L".internal") || host.ends_with(L".home.arpa")) return false;
    for (wchar_t ch:url) if (ch<32 || ch==127) return false;
    req.host=std::move(host);
    req.target=url.substr(start,url.find(L'#')-start);
    return true;
}

// Only an explicitly confirmed paste can perform a GET. Opening a note
// always uses the saved local copy. No cookies, credentials or redirects.
Bytes DownloadGif(GifRequest& req) {
    const auto started=GetTickCount64();
    HttpHandle session(WinHttpOpen(L"NotepadImages/1.5",WINHTTP_ACCESS_TYPE_NO_PROXY,
                                   WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if (!session || !WinHttpSetTimeouts(session.get(),4000,5000,5000,5000)) return {};
    HttpHandle server(WinHttpConnect(session.get(),req.host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
    if (!server || req.cancel) return {};
    const wchar_t* types[]={L"image/gif",nullptr};
    HttpHandle get(WinHttpOpenRequest(server.get(),L"GET",req.target.c_str(),nullptr,
                                      WINHTTP_NO_REFERER,types,WINHTTP_FLAG_SECURE));
    DWORD flags=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION|WINHTTP_DISABLE_REDIRECTS;
    if (!get || !WinHttpSetOption(get.get(),WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags)) ||
        !WinHttpSendRequest(get.get(),nullptr,0,nullptr,0,0,0) || req.cancel ||
        !WinHttpReceiveResponse(get.get(),nullptr)) return {};
    auto header=[&](DWORD id,DWORD& num) {
        DWORD size=sizeof(num);
        return WinHttpQueryHeaders(get.get(),id|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&num,&size,nullptr);
    };
    DWORD status=0, length=0;
    if (!header(WINHTTP_QUERY_STATUS_CODE,status) || status!=200 ||
        (header(WINHTTP_QUERY_CONTENT_LENGTH,length) && length>kGifLimit)) return {};
    Bytes bytes;
    if (length) bytes.reserve(length);
    BYTE buffer[16384];
    while (!req.cancel && !stopping && GetTickCount64()-started<20000) {
        DWORD read=0;
        if (!WinHttpReadData(get.get(),buffer,sizeof(buffer),&read) ||
            bytes.size()+read>kGifLimit) break;
        if (!read) {
            if ((!length || length==bytes.size()) && GifHeader(bytes.data(),bytes.size())) return bytes;
            break;
        }
        bytes.insert(bytes.end(),buffer,buffer+read);
        if (bytes.size()>=14 && !GifHeader(bytes.data(),bytes.size())) break;
    }
    return {};
}

HRESULT CALLBACK GifProgress(HWND window,UINT msg,WPARAM,LPARAM,LONG_PTR context) {
    auto& req=*reinterpret_cast<GifRequest*>(context);
    if (msg==TDN_CREATED) SendMessageW(window,TDM_SET_PROGRESS_BAR_MARQUEE,TRUE,32);
    if (msg==TDN_TIMER && (req.done || stopping)) SendMessageW(window,TDM_CLICK_BUTTON,IDCANCEL,0);
    if (msg==TDN_BUTTON_CLICKED && !req.done) req.cancel=true;
    return S_OK;
}

Bytes FetchGif(HWND h,GifRequest& req) {
    auto dialog=reinterpret_cast<decltype(&TaskDialogIndirect)>(
        GetProcAddress(GetModuleHandleW(L"comctl32.dll"),"TaskDialogIndirect"));
    if (!dialog) return DownloadGif(req);
    TASKDIALOGCONFIG cfg{};
    cfg.cbSize=sizeof(cfg);
    cfg.hwndParent=GetAncestor(h,GA_ROOT);
    cfg.pszWindowTitle=L"Imagens no Bloco de Notas";
    cfg.pszMainInstruction=L"Baixando o GIF…";
    cfg.pszContent=req.host.c_str();
    cfg.dwFlags=TDF_CALLBACK_TIMER|TDF_SHOW_MARQUEE_PROGRESS_BAR|TDF_ALLOW_DIALOG_CANCELLATION;
    cfg.dwCommonButtons=TDCBF_CANCEL_BUTTON;
    cfg.pfCallback=GifProgress;
    cfg.lpCallbackData=LONG_PTR(&req);
    std::thread worker([&] {
        try { req.result=DownloadGif(req); } catch (...) {}
        req.done=true;
    });
    if (!req.done) dialog(&cfg,nullptr,nullptr,nullptr);
    worker.join();
    return std::move(req.result);
}

bool InsertPicture(HWND h,BitmapPtr image,const Bytes* gif=nullptr) {
    if (!image || !IsWindow(h) || (GetWindowLongPtrW(h,GWL_STYLE)&ES_READONLY)) return false;
    UINT dpi = GetDpiForWindow(h);
    RECT client{};
    GetClientRect(h,&client);
    const int width = std::max(80L,client.right-32);
    const double scale = std::min(1.,double(width)/image->GetWidth());
    const int line = std::max(12,MulDiv(21,dpi,96));
    int rows = std::clamp(int((image->GetHeight()*scale+line+12)/line),3,kMaxRows);
    auto name = MakeName(rows,gif!=nullptr);
    if (!Rows(name)) return false;
    const auto path = folder + L"\\" + name;
    if ((!CreateDirectoryW(folder.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) ||
        GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ||
        (gif ? !WriteGifFile(path,*gif) : image->Save(path.c_str(), &kPngEncoder, nullptr) != Gdiplus::Ok)) {
        MessageBoxW(h,L"Não foi possível salvar a imagem em Imagens\\Notepad Images.",
                    L"Imagens no Bloco de Notas",MB_OK|MB_ICONWARNING);
        return true;
    }
    auto sel = Selection(h);
    auto prev = ReadRange(h,sel.cpMin-1,1);
    wstring insert;
    if (!prev.empty() && !Break(prev[0])) insert += L'\r';
    Block pasted{0,0,name,std::clamp(MulDiv(int(image->GetWidth()),96,std::max(96u,dpi)),
                                     1,kMaxWidth),rows};
    pasted.wrap = Wrap::Above;
    insert += Marker(pasted);
    SendMessageW(h, EM_STOPGROUPTYPING,0,0);
    SendMessageW(h, EM_REPLACESEL,TRUE,LPARAM(insert.c_str()));
    SendMessageW(h, EM_STOPGROUPTYPING,0,0);
    SendMessageW(h, EM_SCROLLCARET,0,0);
    return true;
}

bool InsertGif(HWND h,const Bytes& bytes) {
    Gif gif;
    auto image=DecodeGif(bytes,gif);
    if (!image) return false;
    return InsertPicture(h,std::move(image),&bytes);
}

void GifError(HWND h) {
    MessageBoxW(h,L"Não foi possível abrir o GIF. Use um arquivo GIF local válido de até 32 MiB "
                  L"com Ctrl+Alt+G. Para colar um link como texto, use Ctrl+Shift+V.",
                  L"Imagens no Bloco de Notas",MB_OK|MB_ICONINFORMATION);
}

void ChooseGif(HWND h) {
    std::vector<wchar_t> path(32768);
    OPENFILENAMEW ofn{};
    ofn.lStructSize=sizeof(ofn);
    ofn.hwndOwner=GetAncestor(h,GA_ROOT);
    ofn.lpstrTitle=L"Inserir GIF na nota";
    ofn.lpstrFilter=L"Imagens GIF (*.gif)\0*.gif\0";
    ofn.lpstrFile=path.data();
    ofn.nMaxFile=DWORD(path.size());
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT;
    auto editor=GetPropW(h,kProp);
    if (GetOpenFileNameW(&ofn) && !stopping && editor && GetPropW(h,kProp)==editor &&
        !InsertGif(h,ReadGifFile(path.data()))) GifError(h);
}

bool Paste(HWND h) {
    if (GetWindowLongPtrW(h,GWL_STYLE)&ES_READONLY) return false;
    auto input=ClipboardGif(h);
    if (!input.path.empty()) {
        if (!InsertGif(h,ReadGifFile(input.path))) GifError(h);
        return true;
    }
    if (!input.bytes.empty() && InsertGif(h,input.bytes)) return true;
    GifRequest req;
    if (!input.url.empty() && SplitGifUrl(input.url,req,input.picture)) {
        auto editor=GetPropW(h,kProp);
        // Capture the still before a modal dialog or download lets the user
        // copy something else. Never paste a different image on fallback.
        auto still=input.picture ? ReadPicture(h) : BitmapPtr{};
        auto prompt=still
            ? L"Recuperar a animação de "+req.host+L"?\n\n"
              L"Sim — baixar e colar o GIF animado.\n"
              L"Não — colar só a imagem estática.\nCancelar — não colar."
            : L"Baixar o GIF de "+req.host+L" e inserir uma cópia na nota?\n\n"
              L"Sim — baixar e salvar em Imagens\\Notepad Images.\n"
              L"Não — usar a colagem normal.\nCancelar — não colar.";
        int choice=MessageBoxW(h,prompt.c_str(),L"Colar GIF da internet",
                                MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON2);
        auto active=[&] { return !stopping && editor && GetPropW(h,kProp)==editor; };
        if (!active()) return true;
        if (choice==IDYES) {
            auto bytes=FetchGif(h,req);
            if (req.cancel || !active() || InsertGif(h,bytes)) return true;
            if (!still) GifError(h);
            else if (MessageBoxW(h,L"Não foi possível recuperar a animação. "
                     L"Colar a imagem estática que o navegador copiou?",
                     L"Colar GIF da internet",MB_YESNO|MB_ICONINFORMATION)==IDYES && active())
                InsertPicture(h,std::move(still));
        } else if (choice==IDNO) {
            if (still) return InsertPicture(h,std::move(still));
            // The editor's paste guard prevents a second URL prompt.
            SendMessageW(h,WM_PASTE,0,0);
        }
        return true;
    }
    if (!HasPicture()) return false;
    return InsertPicture(h,ReadPicture(h));
}

// Never hold a lock on the original file while a note is open.
BitmapPtr Preview(const wstring& name,Gif& gif) {
    if (!Rows(name)) return {};
    wstring path = folder + L"\\" + name;
    DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES ||
        attrs & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY |
                 FILE_ATTRIBUTE_OFFLINE)) return {};
    if (name.ends_with(L".gif")) return DecodeGif(ReadGifFile(path),gif);
    Gdiplus::Bitmap src(path.c_str());
    if (src.GetLastStatus() != Gdiplus::Ok) return {};
    auto w = src.GetWidth(), h = src.GetHeight();
    if (!GoodSize(w,h)) return {};
    double scale = std::min({1.,1600./w,1000./h});
    int dx = std::max(1,int(w*scale)), dy = std::max(1,int(h*scale));
    BitmapPtr bmp(new Gdiplus::Bitmap(dx,dy,PixelFormat32bppPARGB));
    Gdiplus::Graphics g(bmp.get());
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    if (g.DrawImage(&src,0,0,dx,dy) != Gdiplus::Ok) return {};
    return bmp;
}

// Keep the pixels in the Windows compositor. A drag can then move the
// existing surface without exposing the editor and asking GDI+ to draw again.
// The temporary DIB is retained only for a live resize.
struct Frame {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    int w = 0, h = 0;
    Frame() = default;
    Frame(const Frame&) = delete;
    ~Frame() { reset(); }
    void reset() {
        if (previous) SelectObject(dc,previous);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        previous = nullptr; bitmap = nullptr; dc = nullptr;
        w = h = 0;
    }
    bool prepare(int width, int height) {
        if (dc && width <= w && height <= h) return true;
        reset();
        if (width < 1 || height < 1 || width > 16384 || height > 16384 ||
            int64_t(width)*height > 16000000) return false;
        w = (width+63)&~63;
        h = (height+63)&~63;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* pixels = nullptr;
        dc = CreateCompatibleDC(nullptr);
        if (dc) bitmap = CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        if (bitmap) previous = SelectObject(dc,bitmap);
        if (!previous) { reset(); return false; }
        return true;
    }
};

struct Surface {
    RECT bounds{};
    bool layered = false, ready = false;
    Frame buffer;

    HWND create(HWND edit, PCWSTR title) {
        const DWORD base = WS_EX_NOACTIVATE|WS_EX_NOPARENTNOTIFY;
        auto make = [&](DWORD ex) {
            return CreateWindowExW(ex,L"STATIC",title,WS_CHILD|SS_NOTIFY|WS_CLIPSIBLINGS,
                                   0,0,0,0,edit,nullptr,GetModuleHandleW(nullptr),nullptr);
        };
        HWND hwnd = make(base|WS_EX_LAYERED);
        layered = hwnd && (GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_LAYERED);
        ready = false;
        bounds = {};
        if (!hwnd) hwnd = make(base);
        return hwnd;
    }

    template<typename Draw>
    void show(HWND hwnd, RECT rect, bool repaint, bool bottom, bool reuse, Draw draw) {
        if (!hwnd) return;
        SIZE size{rect.right-rect.left,rect.bottom-rect.top};
        if (size.cx <= 0 || size.cy <= 0) return;
        POINT at{rect.left,rect.top}, src{};
        bool reveal = !ready || !(GetWindowLongPtrW(hwnd,GWL_STYLE)&WS_VISIBLE);
        bool resize = !ready || bounds.right-bounds.left!=size.cx ||
                      bounds.bottom-bounds.top!=size.cy;
        bool move = !ready || bounds.left!=rect.left || bounds.top!=rect.top;
        if (!repaint && !resize && !move && !reveal) return;
        if (layered) {
            bool ok = !repaint && !resize &&
                UpdateLayeredWindow(hwnd,nullptr,&at,nullptr,nullptr,nullptr,0,nullptr,0);
            if (!ok && buffer.prepare(size.cx,size.cy)) {
                draw(buffer.dc,size);
                ok = UpdateLayeredWindow(hwnd,nullptr,&at,&size,buffer.dc,&src,
                                         0,nullptr,ULW_OPAQUE) != FALSE;
            }
            if (!reuse) buffer.reset();
            if (ok) {
                ready = true;
                bounds = rect;
                if (reveal) SetWindowPos(hwnd,bottom ? HWND_BOTTOM : HWND_TOP,0,0,0,0,
                    SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
                return;
            }
            // A classic host or a remote session can reject layered children.
            SetWindowLongPtrW(hwnd,GWL_EXSTYLE,
                GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&~LONG_PTR(WS_EX_LAYERED));
            layered = false;
            reveal = true;
        }
        ready = true;
        bounds = rect;
        if (move || resize || reveal) {
            UINT flags = SWP_NOACTIVATE|SWP_SHOWWINDOW;
            if (!reveal) flags |= SWP_NOZORDER;
            if (!resize && !reveal) flags |= SWP_NOSIZE;
            SetWindowPos(hwnd,bottom ? HWND_BOTTOM : HWND_TOP,at.x,at.y,size.cx,size.cy,flags);
        }
        if (repaint || resize || reveal) InvalidateRect(hwnd,nullptr,FALSE);
        UpdateWindow(hwnd);
    }
};

struct Run {
    int start, length, x, y;
    std::vector<int> widths;
};
struct Flow {
    LONG first=0;
    int step=0, fontHeight=0, fullWidth=0, height=0, sideWidth=0, slot=0;
    Wrap mode=Wrap::Legacy;
    wstring text;
    std::vector<Run> lines;
    // Join the text on both sides of a hidden reference for display only.
    // Selection, editing and undo always use the original RichEdit offsets.
    int split=-1, skip=0;
    LONG native(int i) const { return first+i+(split>=0 && i>=split ? skip : 0); }
    LONG local(LONG cp) const {
        LONG i=cp-first;
        return split>=0 && i>=split ? std::max<LONG>(split,i-skip) : i;
    }
    std::vector<int> advances;
    RECT obstacle{};
    CHARRANGE selection{};
    bool focus=false;
    HFONT font=nullptr;
    ~Flow() { if (font) DeleteObject(font); }
};

struct Tile {
    HWND hwnd = nullptr, cover = nullptr;
    Surface imageLayer, coverLayer;
    Block block{};
    RECT rect{}, coverRect{};
    Gif gif;
    BitmapPtr picture;
    std::unique_ptr<Flow> flow;
    int slotHeight=0;
    POINT squarePos{};
    LONG wrapFloor=0;
    bool pickingText=false;
    LONG textOrigin=0;
    bool selected = false;
    bool dark = false;
    bool hover = false, dragging = false;
    POINT anchor{};
    int startWidth = 0, dragWidth = 0, maxWidth = 0;
    bool pressed = false, moving = false, place = false;
    POINT grab{}, drop{}, lastMouse{};
    int moveW = 0, moveH = 0;
    ~Tile() {
        moving = pressed = dragging = false;
        if (hwnd) DestroyWindow(hwnd);
        if (cover) DestroyWindow(cover);
    }
};

static int Dips(HWND h, int value) {
    return MulDiv(value, std::max(96u,GetDpiForWindow(h)), 96);
}

static int Logical(HWND h, int px) {
    return MulDiv(px,96,std::max(96u,GetDpiForWindow(h)));
}

static POINT MousePoint(LPARAM lp) {
    return {SHORT(LOWORD(lp)), SHORT(HIWORD(lp))};
}

struct Layout {
    RECT image, grip;
    int pad;
};

// Painting, the hit target and the outline share the exact same geometry.
Layout Geometry(const Tile& t) {
    const int w = t.rect.right-t.rect.left;
    const int h = !t.block.floating && t.slotHeight>0 ? t.slotHeight :
                  int(t.rect.bottom-t.rect.top);
    int pad = std::min({Dips(t.hwnd,9),w/4,h/4});
    const int iw = t.picture->GetWidth(), ih = t.picture->GetHeight();
    int want = t.block.width ? Dips(t.hwnd,t.block.width) : iw;
    int room = w-2*pad;
    if (Side(t.block.wrap) && w>=Dips(t.hwnd,310))
        room -= Dips(t.hwnd,158);
    double scale = std::min({double(room)/iw,double(h-2*pad)/ih,double(want)/iw});
    if (t.dragging) scale = double(t.dragWidth)/iw;
    int dx = std::max(1,int(std::lround(iw*scale)));
    int dy = std::max(1,int(std::lround(ih*scale)));
    int left = pad;
    if (!t.moving) {
        if (t.block.wrap == Wrap::Center) left=(w-dx)/2;
        if (t.block.wrap == Wrap::Right || t.block.wrap == Wrap::TextLeft) left=w-pad-dx;
    }
    int top=pad;
    if (t.block.wrap==Wrap::Square) {
        left=pad+t.squarePos.x;
        top=pad+t.squarePos.y;
    }
    int x = left+dx, y = top+dy;
    int radius = std::max(3,std::min(pad,Dips(t.hwnd,7)));
    return {{left,top,x,y},{x-radius,y-radius,x+radius,y+radius},pad};
}

bool Inside(const RECT& rect, POINT pt, int extension=0) {
    RECT r = rect;
    InflateRect(&r,extension,extension);
    return PtInRect(&r,pt) != FALSE;
}

RECT LayoutButton(const Tile& t) {
    const auto box=Geometry(t);
    int a=Dips(t.hwnd,5), n=Dips(t.hwnd,27);
    if (box.image.right-box.image.left < n+2*a || box.image.bottom-box.image.top < n+3*a)
        return {};
    return {box.image.right-a-n,box.image.top+a,box.image.right-a,box.image.top+a+n};
}

void DrawButton(Tile& t,Gdiplus::Graphics& g) {
    auto r=LayoutButton(t);
    if (IsRectEmpty(&r)) return;
    const auto s=g.Save();
    g.TranslateTransform(float(r.left),float(r.top));
    g.ScaleTransform(float(r.right-r.left)/27.f,float(r.bottom-r.top)/27.f);
    Gdiplus::SolidBrush paper(Gdiplus::Color(255,250,251,253));
    Gdiplus::SolidBrush accent(Gdiplus::Color(255,13,110,186));
    Gdiplus::Pen border(Gdiplus::Color(255,144,154,164),1.f);
    Gdiplus::Pen ink(Gdiplus::Color(255,43,56,71),1.5f);
    g.FillRectangle(&paper,0,0,27,27);
    g.DrawRectangle(&border,0,0,26,26);
    g.FillRectangle(&accent,5,5,9,11);
    for (int y:{6,10,14,19}) g.DrawLine(&ink,(y==19 ? 5 : 16),y,21,y);
    g.Restore(s);
}

void DrawFlow(Tile&,HDC);

void DrawTile(Tile& t, HDC dc,bool frameOnly=false) {
    Gdiplus::Graphics g(dc);
    const auto box = Geometry(t);
    const int x = box.image.left, y = box.image.top;
    const int dx = box.image.right-x, dy = box.image.bottom-y;
    auto background=t.dark ? Gdiplus::Color(255,39,39,39) : Gdiplus::Color(255,255,255,255);
    if (frameOnly) {
        Gdiplus::SolidBrush brush(background);
        g.FillRectangle(&brush,x,y,dx,dy);
    } else g.Clear(background);
    g.SetInterpolationMode((t.gif.animated() || t.dragging || (t.moving && t.block.wrap==Wrap::Square)) ? Gdiplus::InterpolationModeBilinear
                                     : Gdiplus::InterpolationModeHighQualityBicubic);
    g.DrawImage(t.picture.get(),x,y,dx,dy);
    if (t.selected || t.hover || t.dragging || t.moving) {
        const auto blue = t.dark ? Gdiplus::Color(255,96,205,255)
                                 : Gdiplus::Color(255,0,103,192);
        Gdiplus::Pen pen(blue,(t.selected || t.dragging || t.moving) ? 2.0f : 1.0f);
        g.DrawRectangle(&pen,x-2,y-2,dx+3,dy+3);
        const auto& r = box.grip;
        Gdiplus::SolidBrush fill(blue);
        Gdiplus::Pen border(Gdiplus::Color(255,255,255,255),1.0f);
        g.FillRectangle(&fill,INT(r.left),INT(r.top),INT(r.right-r.left),INT(r.bottom-r.top));
        g.DrawRectangle(&border,INT(r.left),INT(r.top),INT(r.right-r.left-1),INT(r.bottom-r.top-1));
        if (!t.dragging && !t.moving) DrawButton(t,g);
    }
    if (!frameOnly && t.flow && ((!t.moving && !t.dragging) || t.block.wrap==Wrap::Square)) {
        g.Flush(Gdiplus::FlushIntentionSync);
        DrawFlow(t,dc);
    }
}

void Paint(Tile& t, HDC dc) {
    RECT r{};
    GetClientRect(t.hwnd,&r);
    if (!t.picture || r.right < 1 || r.bottom < 1) return;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = mem && int64_t(r.right)*r.bottom <= 12000000
                ? CreateCompatibleBitmap(dc,r.right,r.bottom) : nullptr;
    if (bmp) {
        auto old = SelectObject(mem,bmp);
        DrawTile(t,mem);
        BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
        SelectObject(mem,old);
        DeleteObject(bmp);
    } else DrawTile(t,dc);
    if (mem) DeleteDC(mem);
}

void Present(Tile& t, const RECT& bounds, bool repaint = true,bool frameOnly=false) {
    bool cached=frameOnly && t.imageLayer.buffer.dc && EqualRect(&bounds,&t.imageLayer.bounds);
    t.imageLayer.show(t.hwnd,bounds,repaint,false,t.dragging || t.moving || t.gif.playing(),
        [&](HDC dc,SIZE) { DrawTile(t,dc,cached); });
}

void RepaintTile(Tile& t) {
    if (!t.moving && !t.dragging) Present(t,t.rect);
}

void ScheduleGif(Tile& t,UINT delay=0) {
    if (!t.hwnd || !t.gif.playing() || stopping) return;
    SetTimer(t.hwnd,kGifTimer,delay ? delay : t.gif.delays[t.gif.index],nullptr);
}

void GifTick(Tile& t) {
    KillTimer(t.hwnd,kGifTimer);
    auto& gif=t.gif;
    if (stopping || !gif.playing() || !t.picture) return;
    RECT viewport{},visible{},image=Geometry(t).image;
    OffsetRect(&image,t.rect.left,t.rect.top);
    GetClientRect(GetParent(t.hwnd),&viewport);
    if (t.pressed || t.dragging || t.place || t.pickingText || !IsWindowVisible(t.hwnd) ||
        IsIconic(GetAncestor(t.hwnd,GA_ROOT)) || !IntersectRect(&visible,&image,&viewport)) {
        ScheduleGif(t,t.pressed || t.dragging ? 65 : 250);
        return;
    }
    UINT next=gif.index+1;
    if (next>=gif.delays.size()) {
        if (!gif.infinite && gif.completed>=gif.repeats) {
            gif.finished=true;
            t.imageLayer.buffer.reset();
            return;
        }
        if (!gif.infinite) ++gif.completed;
        next=0;
    }
    if (t.picture->SelectActiveFrame(&Gdiplus::FrameDimensionTime,next)!=Gdiplus::Ok) {
        gif.finished=true;
        t.imageLayer.buffer.reset();
        return;
    }
    gif.index=next;
    ScheduleGif(t);
    Present(t,t.rect,true,true);
}

void ToggleGif(Tile& t) {
    auto& gif=t.gif;
    if (!gif.animated()) return;
    KillTimer(t.hwnd,kGifTimer);
    if (gif.finished) {
        if (t.picture->SelectActiveFrame(&Gdiplus::FrameDimensionTime,0)!=Gdiplus::Ok) return;
        gif.index=gif.completed=0;
        gif.finished=gif.paused=false;
        RepaintTile(t);
    } else gif.paused=!gif.paused;
    if (gif.paused) t.imageLayer.buffer.reset();
    else ScheduleGif(t);
}

int LineHeight(HWND h, const Block& b) {
    POINTL a{},z{};
    if (Position(h,b.after-2,a) && Position(h,b.after-1,z) &&
        z.y-a.y > 0 && z.y-a.y <= 1024) return z.y-a.y;
    return std::max(1,Dips(h,18));
}

int FlowFontHeight(HWND edit,int step,CHARFORMAT2W& fmt) {
    fmt.cbSize=sizeof(fmt);
    SendMessageW(edit,EM_GETCHARFORMAT,SCF_DEFAULT,LPARAM(&fmt));
    UINT zoom=0,den=0;
    SendMessageW(edit,EM_GETZOOM,WPARAM(&zoom),LPARAM(&den));
    if (fmt.yHeight<=0) return std::max(4,int(step*0.82));
    int pixels=MulDiv(fmt.yHeight,GetDpiForWindow(edit),1440);
    if (den && zoom) pixels=MulDiv(pixels,zoom,den);
    return std::clamp(pixels,4,step);
}

HFONT FlowFont(int fh,const CHARFORMAT2W& fmt) {
    return CreateFontW(-fh,0,0,0,fmt.wWeight ? fmt.wWeight : FW_NORMAL,
        (fmt.dwEffects&CFE_ITALIC)!=0,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,
        fmt.szFaceName[0] ? fmt.szFaceName : L"Consolas");
}

// The plain-text control cannot indent individual paragraphs. Lay out the
// following text visually, keeping every native document offset unchanged.
// Stop at a paragraph or a native line boundary. Never paint over an
// unmeasured suffix, another attachment, or text that won't fit.
bool PrepareFlow(HWND edit,Tile& t,RECT& bounds,LONG count,CHARRANGE sel) {
    auto clear=[&](){bool was=bool(t.flow);t.flow.reset();return was;};
    if (!Side(t.block.wrap) || bounds.right-bounds.left<Dips(edit,310)) return clear();
    int w=bounds.right-bounds.left, slot=bounds.bottom-bounds.top;
    int step=LineHeight(edit,t.block);
    if (step<4 || step>240 || slot<step*2) return clear();
    LONG first=t.block.after;
    const int cap=24576;
    wstring raw=ReadRange(edit,first,cap);
    int height=slot, taken=0;
    const int maxHeight=std::min(8192,slot+std::min(40,t.block.rows+4)*step);
    if (!raw.empty()) {
        while (taken<int(raw.size())) {
            if (wstring_view(raw).substr(taken).starts_with(kPrefix)) break;
            auto eol=raw.find_first_of(L"\r\n",taken);
            const bool last=eol==wstring::npos;
            int end=last ? int(raw.size()) : int(eol)+1;
            if (last && first+end<count) break;
            POINTL at{};
            if (!Position(edit,first+end,at)) break;
            int bottom=at.y-bounds.top+(last?step:0);
            if (bottom<=height || bottom>maxHeight) break;
            taken=end;
            height=bottom;
            if (height-slot>=slot || last) break;
        }
        if (!taken && !raw.starts_with(kPrefix)) {
            // A very long first paragraph may cover many screens. Reflow a
            // bounded prefix and leave the rest under native editor control.
            const auto end=raw.find_first_of(L"\r\n");
            const LONG limit=LONG(end==wstring::npos ? raw.size() : end);
            const auto line=SendMessageW(edit,EM_EXLINEFROMCHAR,0,first);
            if (line>=0) {
                for (int n=std::min(t.block.rows,32);n>0;n/=2) {
                    const LONG cp=LONG(SendMessageW(edit,EM_LINEINDEX,line+n,0));
                    POINTL edge{};
                    if (cp<=first || cp-first>limit ||
                        IS_HIGH_SURROGATE(raw[cp-first-1]) || !Position(edit,cp,edge)) continue;
                    const LONG bottom=edge.y-bounds.top;
                    if (bottom<=slot || bottom>maxHeight) continue;
                    taken=cp-first;
                    height=bottom;
                    break;
                }
            }
        }
        if (!taken) return clear();
    } else if (first!=count) return clear();
    raw.resize(taken);
    if (raw.find(L'\0')!=wstring::npos) return clear();
    // Compute the image rectangle against just the slot, not the text below.
    RECT saved=t.rect;
    t.rect=bounds;
    const auto box=Geometry(t);
    t.rect=saved;
    int gap=Dips(edit,14);
    int left=t.block.wrap==Wrap::TextRight ? box.image.right+gap : box.pad;
    int right=t.block.wrap==Wrap::TextLeft ? box.image.left-gap : w-box.pad;
    if (right-left<Dips(edit,100) || int64_t(w)*height>15000000) return clear();
    bool focus=GetFocus()==edit;
    CHARFORMAT2W fmt{};
    int fh=FlowFontHeight(edit,step,fmt);
    if (t.flow) {
        auto& f=*t.flow;
        if (f.first==first && f.text==raw && f.fullWidth==w && f.height==height &&
            f.slot==slot && f.mode==t.block.wrap && f.step==step &&
            f.fontHeight==fh && f.sideWidth==right-left) {
            bool changed=f.focus!=focus || f.selection.cpMin!=sel.cpMin ||
                         f.selection.cpMax!=sel.cpMax;
            f.selection=sel; f.focus=focus;
            bounds.bottom=bounds.top+height;
            return changed;
        }
    }
    auto f=std::make_unique<Flow>();
    f->selection=sel; f->focus=focus; f->first=first; f->step=step;
    f->fullWidth=w; f->height=height; f->fontHeight=fh;
    f->slot=slot; f->mode=t.block.wrap; f->sideWidth=right-left;
    f->text=std::move(raw);
    f->font=FlowFont(fh,fmt);
    if (!f->font) return clear();
    HDC dc=CreateCompatibleDC(nullptr);
    if (!dc) return clear();
    struct Cleanup { HDC dc; HGDIOBJ font; ~Cleanup(){SelectObject(dc,font);DeleteDC(dc);} };
    Cleanup back{dc,SelectObject(dc,f->font)};
    int pos=0, y=box.pad;
    const int size=int(f->text.size());
    // Tabs are measured as a single wide space, never changed in the file.
    wstring display=f->text;
    std::replace(display.begin(),display.end(),L'\t',L'\u2003');
    do {
        bool beside=y<box.image.bottom+box.pad;
        int x=beside ? left : box.pad;
        int space=(beside ? right : w-box.pad)-x;
        if (y+step>height) return clear();
        auto newline=display.find_first_of(L"\r\n",pos);
        int remaining=(newline==wstring::npos?size:int(newline))-pos;
        int n=remaining;
        std::vector<int> widths(remaining+1);
        if (remaining) {
            SIZE extent{};
            if (!GetTextExtentExPointW(dc,display.data()+pos,remaining,space,
                                       &n,widths.data()+1,&extent) || n<=0) return clear();
            if (n<remaining) {
                int split=n;
                while (split>0 && !iswspace(display[pos+split-1])) --split;
                if (split) n=split;
                if (n>0 && IS_HIGH_SURROGATE(display[pos+n-1])) --n;
                if (!n) return clear();
            }
        }
        widths.resize(n+1);
        f->lines.push_back({pos,n,x,y,std::move(widths)});
        pos+=n;
        if (pos<size && Break(display[pos])) ++pos;
        y+=step;
    } while (pos<size);
    bounds.bottom=bounds.top+height;
    t.flow=std::move(f);
    return true;
}

// Measure once per text/font change. During a drag only the break positions
// change. Never insert spaces or line endings to emulate text wrapping.
bool MeasureSquare(Flow& f) {
    wstring display=f.text;
    for (auto& c:display) {
        if (c==L'\t') c=L'\u2003';
        if (Break(c)) c=L' ';
    }
    f.advances.assign(display.size()+1,0);
    if (display.empty()) return true;
    HDC dc=CreateCompatibleDC(nullptr);
    if (!dc) return false;
    HGDIOBJ font=SelectObject(dc,f.font);
    SIZE measured{};
    BOOL ok=GetTextExtentExPointW(dc,display.data(),int(display.size()),INT_MAX,
                                  nullptr,f.advances.data()+1,&measured);
    SelectObject(dc,font);
    DeleteDC(dc);
    return ok && std::is_sorted(f.advances.begin(),f.advances.end());
}

// One baseline can hold two separate runs. A real paragraph break always
// starts the next row, even if the right-hand portion is still empty.
int BreakSquare(Flow& f,Layout box,int margin,int gap,int minimum,bool atEnd) {
    const int size=int(f.text.size()), step=f.step;
    auto& adv=f.advances;
    const auto& pic=box.image;
    int row=0, pos=0, y=0;
    bool trailing=size==0 || (atEnd && Break(f.text.back()));
    while (pos<size || trailing) {
        if (y+step>8192) return -1;
        bool overlap=y+step>pic.top-box.pad && y<pic.bottom+box.pad;
        int leftEnd=overlap ? int(pic.left)-gap : f.fullWidth-margin;
        int rightStart=int(pic.right)+gap;
        for (int part=0;part<(overlap?2:1);++part) {
            int x=part ? rightStart : margin;
            int room=(part ? f.fullWidth-margin : leftEnd)-x;
            if (room<(overlap?minimum:1)) continue;
            int end=pos;
            while (end<size && !Break(f.text[end]) && adv[end+1]-adv[pos]<=room) ++end;
            if (end<size && !Break(f.text[end])) {
                int cut=end;
                while (cut>pos && !iswspace(f.text[cut-1])) --cut;
                if (cut>pos) {
                    end=cut;
                } else if (overlap && (pos==0 || iswspace(f.text[pos-1]))) {
                    // Preserve a whole word when it fits in the next column.
                    // Very long tokens must always make forward progress.
                    int nextRoom=part ? int(pic.left)-gap-margin : f.fullWidth-margin-rightStart;
                    if (part && y+step>=pic.bottom+box.pad) nextRoom=f.fullWidth-2*margin;
                    if (nextRoom>room) {
                        int word=end;
                        while (word<size && !iswspace(f.text[word]) &&
                               adv[word+1]-adv[pos]<=nextRoom) ++word;
                        if (word==size || iswspace(f.text[word])) continue;
                    }
                }
                if (end>pos && IS_HIGH_SURROGATE(f.text[end-1])) --end;
                if (end==pos) {
                    if (overlap) continue;
                    return -1;
                }
            }
            if (row==int(f.lines.size())) f.lines.push_back({});
            auto& run=f.lines[row++];
            run.start=pos; run.length=end-pos; run.x=x; run.y=y;
            run.widths.resize(run.length+1);
            for (int i=0;i<=run.length;++i) run.widths[i]=adv[pos+i]-adv[pos];
            pos=end;
            if (pos==size) { trailing=false; break; }
            if (Break(f.text[pos])) { ++pos; break; }
        }
        y+=step;
    }
    f.lines.resize(row);
    return row ? y : -1;
}

// A square uses the native lines around its anchor. It may sit above or
// below the reference, including midway through a wrapped paragraph.
// Only hide ranges whose original positions and replacement runs are known.
bool PrepareSquare(HWND edit,Tile& t,RECT& bounds,LONG count,CHARRANGE sel,
                   POINT desired,bool& changed) {
    const auto& b=t.block;
    const int step=LineHeight(edit,b), w=bounds.right-bounds.left;
    const int slot=bounds.bottom-bounds.top;
    if (w<32 || step<4 || step>240 || slot<step*2) return false;
    const int budget=std::min(8192,14000000/w);
    if (slot>budget-step) return false;
    RECT saved=t.rect;
    t.rect=bounds;
    t.squarePos={};
    auto box=Geometry(t);
    t.rect=saved;
    const int outerW=box.image.right+box.pad, outerH=box.image.bottom+box.pad;
    const int room=std::max(0,budget-std::max(slot,outerH)-2*step);
    LONG first=b.first;
    const LONG anchorLine=LONG(SendMessageW(edit,EM_EXLINEFROMCHAR,0,b.first));
    if (anchorLine<0) return false;
    if (desired.y<0 && first>0 && anchorLine>0) {
        int lines=(std::min<int>(-desired.y,room)+step-1)/step;
        LONG cp=LONG(SendMessageW(edit,EM_LINEINDEX,std::max(0L,anchorLine-lines),0));
        if (cp>=0) cp=std::max(t.wrapFloor,cp);
        if (cp>=0 && cp<first && first-cp<=32768) {
            first=cp;
            LONG start=std::max(0L,cp-kRange);
            for (const auto& prev:Blocks(edit,start,b.first-start)) {
                if (prev.after<=first) continue;
                first=prev.after;
                if (prev.wrap==Wrap::Square || Side(prev.wrap)) first=b.first;
            }
        }
    }
    POINTL top{};
    if (!Position(edit,first,top) || top.y>bounds.top) return false;
    int above=bounds.top-top.y;
    if (above>room+step) return false;
    auto prefix=ReadRange(edit,first,b.first-first);
    if (LONG(prefix.size())!=b.first-first) return false;
    const LONG afterLine=LONG(SendMessageW(edit,EM_EXLINEFROMCHAR,0,b.after));
    if (afterLine<0) return false;
    RECT client{};
    GetClientRect(edit,&client);
    int available=std::max(0,(budget-slot-above-step)/step);
    int rows=std::min(available,std::max({24,int(client.bottom)*3/(2*step),
                                         int(desired.y)/step+12}));
    LONG last=b.after;
    while (rows>0) {
        LONG cp=LONG(SendMessageW(edit,EM_LINEINDEX,afterLine+rows,0));
        if (cp<0) cp=count;
        if (cp>=b.after && cp-b.after<=32768 && cp<=count) { last=cp; break; }
        rows/=2;
    }
    auto suffix=ReadRange(edit,b.after,last-b.after);
    if (LONG(suffix.size())!=last-b.after) return false;
    size_t next=0;
    while ((next=suffix.find(kPrefix,next))!=wstring::npos) {
        if (next==0 || Break(suffix[next-1])) {
            suffix.resize(next);
            last=b.after+LONG(next);
            break;
        }
        ++next;
    }
    POINTL end{};
    if (!Position(edit,last,end)) return false;
    bool atEnd=last==count;
    int height=end.y-top.y+(atEnd ? step : 0);
    if (height<slot+above || height>budget) return false;
    if (atEnd) {
        // Keep a free drop in the empty part of the page accessible after a resize.
        int extent=std::max<int>(client.bottom-top.y,slot+above);
        height=std::max(height,std::min({budget,extent,int(desired.y)+above+outerH}));
    }
    t.squarePos.x=std::clamp(int(desired.x),0,std::max(0,w-outerW));
    t.squarePos.y=std::clamp(int(desired.y)+above,0,std::max(0,height-outerH));
    OffsetRect(&box.image,t.squarePos.x,t.squarePos.y);
    CHARFORMAT2W fmt{};
    int fh=FlowFontHeight(edit,step,fmt);
    bool focus=GetFocus()==edit;
    if (prefix.find(L'\0')!=wstring::npos || suffix.find(L'\0')!=wstring::npos) return false;
    int split=int(prefix.size());
    prefix+=suffix;
    if (!t.flow || t.flow->mode!=Wrap::Square || t.flow->fontHeight!=fh ||
        t.flow->step!=step || t.flow->text!=prefix) {
        auto fresh=std::make_unique<Flow>();
        fresh->mode=Wrap::Square; fresh->step=step; fresh->fontHeight=fh;
        fresh->font=FlowFont(fh,fmt);
        fresh->text=std::move(prefix);
        if (!fresh->font || !MeasureSquare(*fresh)) return false;
        t.flow=std::move(fresh);
        changed=true;
    }
    auto& f=*t.flow;
    if (f.focus!=focus || f.selection.cpMin!=sel.cpMin || f.selection.cpMax!=sel.cpMax ||
        f.first!=first || f.skip!=b.after-b.first || f.split!=split) changed=true;
    f.first=first; f.split=split; f.skip=b.after-b.first;
    f.selection=sel; f.focus=focus; f.slot=slot;
    if (f.fullWidth!=w || !EqualRect(&f.obstacle,&box.image) || f.lines.empty() ||
        f.height!=height || changed) {
        f.fullWidth=w;
        int bottom=BreakSquare(f,box,0,Dips(edit,14),std::max(Dips(edit,50),fh*3),atEnd);
        if (bottom<0 || bottom>budget) return false;
        if (bottom>height && !atEnd && !t.dragging && !f.text.empty()) return false;
        if (atEnd) height=std::max(bottom,height);
        f.height=height;
        f.obstacle=box.image;
        changed=true;
    }
    bounds.top=top.y; bounds.bottom=top.y+height;
    return true;
}

int HitColumn(const Run& r,int x) {
    auto it=std::lower_bound(r.widths.begin(),r.widths.end(),x-r.x);
    int i=int(it-r.widths.begin());
    if (i>0 && (i>r.length || (x-r.x)*2<r.widths[i-1]+r.widths[i])) --i;
    return i;
}

const Run& ClosestRun(const Flow& f,POINT pt) {
    const Run* best=&f.lines.front();
    int64_t dist=INT64_MAX;
    for (auto& r:f.lines) {
        int dy=std::max({0,int(r.y-pt.y),int(pt.y-r.y)-f.step+1});
        int dx=std::max({0,int(r.x-pt.x),int(pt.x)-r.x-r.widths.back()});
        int64_t score=int64_t(dy)*65536+std::min(dx,65535);
        if (score<dist) { best=&r; dist=score; }
    }
    return *best;
}

LONG HitText(const Flow& f,POINT pt) {
    const auto& r=ClosestRun(f,pt);
    int i=r.start+HitColumn(r,pt.x);
    if (i<int(f.text.size()) && IS_LOW_SURROGATE(f.text[i]) && i>0) --i;
    return f.native(i);
}

void DrawFlow(Tile& t,HDC dc) {
    const auto& f=*t.flow;
    auto state=SaveDC(dc);
    SelectObject(dc,f.font);
    COLORREF fg=t.dark ? RGB(247,247,247) : RGB(25,25,25);
    SetTextColor(dc,fg);
    SetBkMode(dc,TRANSPARENT);
    LONG a=f.local(f.selection.cpMin), b=f.local(f.selection.cpMax);
    for (size_t i=0;i<f.lines.size();++i) {
        auto& r=f.lines[i];
        int l=std::clamp(int(a)-r.start,0,r.length);
        int u=std::clamp(int(b)-r.start,0,r.length);
        if (l<u) {
            RECT s{r.x+r.widths[l],r.y,r.x+r.widths[u],r.y+f.step};
            SetDCBrushColor(dc,t.dark?RGB(0,90,148):RGB(170,218,255));
            FillRect(dc,&s,HBRUSH(GetStockObject(DC_BRUSH)));
        }
        auto line=f.text.substr(r.start,r.length);
        std::replace(line.begin(),line.end(),L'\t',L'\u2003');
        if (r.length) TextOutW(dc,r.x,r.y,line.data(),r.length);
        if (f.selection.cpMin==f.selection.cpMax && f.focus && a>=r.start && a<=r.start+r.length &&
            (i+1==f.lines.size() || a<f.lines[i+1].start)) {
            int x=r.x+r.widths[l];
            RECT caret{x,r.y,x+Dips(t.hwnd,2),r.y+f.step};
            SetDCBrushColor(dc,fg);
            FillRect(dc,&caret,HBRUSH(GetStockObject(DC_BRUSH)));
        }
    }
    RestoreDC(dc,state);
}

// The reference stays where it was typed. Only its own paragraph is hidden
// after a move. The image is a separate sibling, never a desktop popup.
LRESULT CALLBACK CoverProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                           UINT_PTR id, DWORD_PTR data) {
    auto& t = *reinterpret_cast<Tile*>(data);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            if (t.coverLayer.layered) { ValidateRect(hwnd,nullptr); return 0; }
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd,&ps);
            SetDCBrushColor(dc,t.dark ? RGB(39,39,39) : RGB(255,255,255));
            FillRect(dc,&ps.rcPaint,HBRUSH(GetStockObject(DC_BRUSH)));
            EndPaint(hwnd,&ps);
            return 0;
        }
        case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr,IDC_IBEAM)); return TRUE;
        case WM_LBUTTONDOWN: {
            HWND edit = GetParent(hwnd);
            LONG pos = t.block.after;
            SetFocus(edit);
            SendMessageW(edit,EM_SETSEL,pos,pos);
            return 0;
        }
        case WM_NCDESTROY:
            t.cover = nullptr;
            RemoveWindowSubclass(hwnd,CoverProc,id);
            break;
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}

void CoverReference(Tile& t, HWND edit, RECT area, LONG top, bool repaint=false) {
    POINTL p{};
    LONG end = t.block.after-t.block.rows+1;
    LONG bottom = Position(edit,end,p) ? p.y : top;
    if (bottom <= top) {
        POINTL last{};
        if (Position(edit,end-1,last)) bottom = std::max(top,LONG(last.y));
        bottom += Dips(edit,20);
    }
    RECT r{area.left,std::max(0L,top),area.right,std::min(area.bottom,bottom)};
    if (top >= area.bottom || bottom <= 0 || bottom-top > 16384) {
        if (t.cover && !IsRectEmpty(&t.coverRect)) ShowWindow(t.cover,SW_HIDE);
        t.coverRect = {};
        return;
    }
    if (!t.cover) {
        t.cover = t.coverLayer.create(edit,L"");
        if (!t.cover) return;
        if (!SetWindowSubclass(t.cover,CoverProc,1,DWORD_PTR(&t))) {
            DestroyWindow(t.cover);
            t.cover = nullptr;
            return;
        }
    }
    if (repaint || !EqualRect(&r,&t.coverRect)) {
        t.coverRect = r;
        t.coverLayer.show(t.cover,r,repaint,true,false,[&](HDC dc,SIZE size) {
            RECT full{0,0,size.cx,size.cy};
            SetDCBrushColor(dc,t.dark ? RGB(39,39,39) : RGB(255,255,255));
            FillRect(dc,&full,HBRUSH(GetStockObject(DC_BRUSH)));
        });
    }
}

RECT WorkArea(HWND edit) {
    RECT r{}, client{};
    GetClientRect(edit,&client);
    SendMessageW(edit,EM_GETRECT,0,LPARAM(&r));
    if (r.right<=r.left) r=client;
    r.left = std::max(0L,r.left);
    r.right = std::min(client.right,r.right);
    r.top = 0;
    r.bottom = client.bottom;
    return r;
}

// Selecting a reference in another part of the note must not scroll the
// image out of view. Preserve the viewport for both selection and edits.
struct KeepScroll {
    HWND edit;
    POINT pos{};
    explicit KeepScroll(HWND h): edit(h) {
        SendMessageW(edit,EM_GETSCROLLPOS,0,LPARAM(&pos));
    }
    ~KeepScroll() {
        POINT now{};
        SendMessageW(edit,EM_GETSCROLLPOS,0,LPARAM(&now));
        if (now.x!=pos.x || now.y!=pos.y)
            SendMessageW(edit,EM_SETSCROLLPOS,0,LPARAM(&pos));
    }
};

bool SameReference(HWND edit, const Block& b) {
    if (b.first > 0) {
        auto prev = ReadRange(edit,b.first-1,1);
        if (prev.empty() || !Break(prev[0])) return false;
    }
    return ReadRange(edit,b.first,b.after-b.first) == Marker(b);
}

// Commit one undoable text operation, without rewriting text between the
// original and new visual positions. Keep padding lines editable on detach.
bool ReplaceBlock(HWND edit, const Block& old, const Block& next, bool select=true) {
    if ((GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY) || !SameReference(edit,old))
        return false;
    auto replacement = Marker(next);
    const LONG selectLength = LONG(replacement.size());
    LONG last = old.after;
    // Undo selects the old replacement span. Keep that span complete so
    // undo restores an inline image, not a partial selection of its name.
    if (!old.floating && next.floating) replacement.append(old.rows-1,L'\r');
    if (old.floating && !next.floating) {
        auto padding=ReadRange(edit,last,next.rows-1);
        for (wchar_t c:padding) {
            if (c!=L'\r') break;
            ++last;
        }
    }
    KeepScroll keep(edit);
    CHARRANGE range{old.first,last};
    SendMessageW(edit,EM_STOPGROUPTYPING,0,0);
    SendMessageW(edit,EM_EXSETSEL,0,LPARAM(&range));
    auto sel = Selection(edit);
    if (sel.cpMin != old.first || sel.cpMax != last) return false;
    SendMessageW(edit,EM_REPLACESEL,TRUE,LPARAM(replacement.c_str()));
    SendMessageW(edit,EM_STOPGROUPTYPING,0,0);
    if (ReadRange(edit,range.cpMin,LONG(replacement.size())) != replacement) return false;
    range.cpMax = range.cpMin+selectLength;
    if (!select) range.cpMin = range.cpMax;
    SendMessageW(edit,EM_EXSETSEL,0,LPARAM(&range));
    return true;
}

enum LayoutId : UINT { AboveLeft=101,AboveCenter,AboveRight,AlongRight,AlongLeft,Front,Around,Playback };
UINT CurrentLayout(const Block& b) {
    if (b.floating) return Front;
    if (b.wrap==Wrap::Square) return Around;
    return b.wrap==Wrap::Legacy ? AboveLeft : UINT(AboveLeft)+UINT(b.wrap)-1;
}

HMENU BuildMenu(const Block& b) {
    HMENU menu=CreatePopupMenu();
    if (!menu) return nullptr;
    AppendMenuW(menu,MF_STRING|MF_DISABLED,0,L"IMAGEM ENTRE PARÁGRAFOS");
    AppendMenuW(menu,MF_STRING,AboveLeft,L"Acima e abaixo  ·  à &esquerda");
    AppendMenuW(menu,MF_STRING,AboveCenter,L"Acima e abaixo  ·  &centralizada");
    AppendMenuW(menu,MF_STRING,AboveRight,L"Acima e abaixo  ·  à &direita");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING|MF_DISABLED,0,L"TEXTO AO REDOR");
    AppendMenuW(menu,MF_STRING,Around,L"&Quadrado  ·  posição livre, texto dos dois lados");
    AppendMenuW(menu,MF_STRING,AlongRight,L"Imagem à esquerda  ·  texto à direi&ta");
    AppendMenuW(menu,MF_STRING,AlongLeft,L"Imagem à direita  ·  texto à e&squerda");
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuW(menu,MF_STRING,Front,L"Em &frente ao texto  ·  posição livre");
    CheckMenuRadioItem(menu,AboveLeft,Around,CurrentLayout(b),MF_BYCOMMAND);
    return menu;
}

bool ApplyLayout(Tile& t,UINT cmd) {
    if (cmd<AboveLeft || cmd>Around || t.dragging || t.pressed || t.pickingText) return false;
    auto edit=GetParent(t.hwnd);
    Block b=t.block;
    if (cmd==CurrentLayout(b) && (b.floating || b.wrap!=Wrap::Legacy)) return true;
    if (!SameReference(edit,b)) return false;
    auto box=Geometry(t);
    const int dx=box.image.right-box.image.left;
    const int dy=box.image.bottom-box.image.top;
    b.width=std::clamp(Logical(edit,dx),1,kMaxWidth);
    if (cmd==Front) {
        POINTL at{};
        if (!Position(edit,b.first,at)) return false;
        b.floating=true;
        b.wrap=Wrap::Legacy;
        b.rows=1;
        b.x=std::clamp(Logical(edit,t.rect.left+box.image.left-box.pad-WorkArea(edit).left),
                       0,kMaxOffset);
        b.y=std::clamp(Logical(edit,t.rect.top+box.image.top-box.pad-at.y),-kMaxOffset,kMaxOffset);
    } else {
        if (b.floating) {
            int step=LineHeight(edit,b);
            b.rows=std::clamp((dy+2*box.pad+step-1)/step+1,3,kResizeRows);
        } else if (b.width && t.block.width) b.width=t.block.width;
        b.floating=false;
        b.x=b.y=0;
        if (cmd==Around) {
            b.wrap=Wrap::Square;
            auto area=WorkArea(edit);
            if (t.block.floating) {
                POINTL at{};
                if (!Position(edit,b.first,at)) return false;
                b.x=std::max(0,Logical(edit,t.rect.left-area.left));
                b.y=Logical(edit,t.rect.top-at.y);
            } else {
                int width=area.right-area.left;
                int room=std::max(1,width-2*box.pad);
                // Open a useful column on each side of a wide screenshot.
                int aim=std::min(dx,std::max(room/2,room-2*Dips(edit,146)));
                b.width=std::clamp(Logical(edit,aim),1,kMaxWidth);
                b.x=std::max(0,Logical(edit,(room-aim)/2));
            }
        } else b.wrap=Wrap(cmd-AboveLeft+1);
    }
    bool changed=ReplaceBlock(edit,t.block,b,false);
    if (changed) {
        t.place=true;
        PostMessageW(edit,refreshMsg,0,0);
        if (cmd!=Front && cmd!=Around && (t.block.floating || Side(b.wrap))) {
            // Scroll to the reference when the free image was far from its anchor.
            POINTL origin{};
            if (Position(edit,t.block.first,origin) &&
               (origin.y<0 || origin.y>=WorkArea(edit).bottom))
                SendMessageW(edit,EM_SCROLLCARET,0,0);
        }
    }
    return changed;
}

void ShowLayout(Tile& t,POINT screen) {
    HWND win=t.hwnd, edit=GetParent(win);
    if (t.dragging || t.pressed || t.pickingText ||
        (GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY)) return;
    HMENU menu=BuildMenu(t.block);
    if (!menu) return;
    if (t.gif.animated()) {
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,Playback,t.gif.finished ? L"Reproduzir GIF novamente" :
                    t.gif.paused ? L"Continuar GIF" : L"Pausar GIF");
    }
    Block before=t.block;
    Tile* id=&t;
    SetFocus(edit);
    UINT command=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,
                                  screen.x,screen.y,edit,nullptr);
    DestroyMenu(menu);
    // The menu has a nested message loop. Revalidate the object and the
    // text it belongs to in case the tab was changed while it was open.
    auto live=static_cast<Tile*>(GetPropW(win,kTileProp));
    if (!command || stopping || live!=id ||
        GetParent(win)!=edit) return;
    auto& current=*live;
    if (current.block.first==before.first && Marker(current.block)==Marker(before)) {
        if (command==Playback) ToggleGif(current);
        else ApplyLayout(current,command);
    }
}

void ShowLayoutAtButton(Tile& t) {
    auto r=LayoutButton(t);
    POINT p{r.left,r.bottom};
    ClientToScreen(t.hwnd,&p);
    ShowLayout(t,p);
}

// Move a protected block to a paragraph boundary. Never split a paragraph,
// another image reference, or an existing UTF-16 character. A single
// replacement permits Ctrl+Z to restore the entire previous arrangement.
bool MoveProtected(HWND edit, const Block& from, Block to, LONG y) {
    if (GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY || !SameReference(edit,from))
        return false;
    auto area=WorkArea(edit);
    POINTL p{area.left+1,std::clamp(y,0L,std::max(0L,area.bottom-1))};
    LONG cp=LONG(SendMessageW(edit,EM_CHARFROMPOS,0,LPARAM(&p)));
    if (cp<0) return false;
    LONG line=LONG(SendMessageW(edit,EM_EXLINEFROMCHAR,0,cp));
    LONG dest=LONG(SendMessageW(edit,EM_LINEINDEX,line,0));
    if (dest<0) return false;
    if (dest>=from.first && dest<=from.after) {
        if (from.wrap==to.wrap) return true;
        return ReplaceBlock(edit,from,to,false);
    }
    auto nearby=Blocks(edit,std::max(0L,dest-2*kRange),4*kRange);
    for (const auto& b:nearby)
        if (dest>=b.first && dest<b.after) {
            dest=from.first<b.first ? b.after : b.first;
            break;
        }
    // Snap to the start of a logical paragraph also when word wrap is on.
    auto prev=ReadRange(edit,std::max(0L,dest-32768),std::min(32768L,dest));
    if (!prev.empty() && !Break(prev.back())) {
        size_t at=prev.find_last_of(L"\r\n");
        if (at==wstring::npos && dest>LONG(prev.size())) return false;
        dest-=LONG(prev.size()-(at==wstring::npos?0:at+1));
    }
    if (dest>=from.first && dest<=from.after) return ReplaceBlock(edit,from,to,false);
    LONG a=std::min(dest,from.first), z=std::max(dest,from.after);
    if (z-a>4*1024*1024) return false;
    auto segment=ReadRange(edit,a,z-a);
    if (segment.size()!=size_t(z-a) || segment.find(L'\0')!=wstring::npos ||
        segment.substr(from.first-a,from.after-from.first)!=Marker(from)) return false;
    segment.erase(from.first-a,from.after-from.first);
    const auto token=Marker(to);
    size_t insert=dest<from.first ? 0 : segment.size();
    segment.insert(insert,token);
    KeepScroll keep(edit);
    CHARRANGE range{a,z};
    SendMessageW(edit,EM_STOPGROUPTYPING,0,0);
    SendMessageW(edit,EM_EXSETSEL,0,LPARAM(&range));
    auto sel=Selection(edit);
    if (sel.cpMin!=a || sel.cpMax!=z || !SameReference(edit,from)) return false;
    SendMessageW(edit,EM_REPLACESEL,TRUE,LPARAM(segment.c_str()));
    SendMessageW(edit,EM_STOPGROUPTYPING,0,0);
    LONG caret=a+LONG(insert+token.size());
    SendMessageW(edit,EM_SETSEL,caret,caret);
    return true;
}

// Draw one opaque frame for the picture and the surrounding text. No native
// selection, scroll or document change is needed until the mouse is released.
bool PreviewSquare(Tile& t,POINT drop) {
    auto h=GetParent(t.hwnd);
    auto area=WorkArea(h);
    POINTL start{},end{};
    if (!Position(h,t.block.first,start) || !Position(h,t.block.after,end)) return false;
    GETTEXTLENGTHEX size{GTL_NUMCHARS,1200};
    LONG count=LONG(SendMessageW(h,EM_GETTEXTLENGTHEX,WPARAM(&size),0));
    RECT bounds{area.left,start.y,area.right,end.y};
    POINT desired{drop.x-area.left,drop.y-start.y};
    bool changed=false;
    auto previous=t.squarePos;
    try {
        if (!PrepareSquare(h,t,bounds,count,Selection(h),desired,changed)) {
            t.squarePos=previous;
            t.flow.reset();
            return false;
        }
    } catch (...) {
        t.squarePos=previous;
        t.flow.reset();
        return false;
    }
    t.rect=bounds;
    t.drop={bounds.left+t.squarePos.x,bounds.top+t.squarePos.y};
    Present(t,bounds,changed);
    return true;
}

void PressImage(Tile& t, POINT pt) {
    HWND edit = GetParent(t.hwnd);
    SetFocus(edit);
    t.grab = pt;
    t.lastMouse = {t.rect.left+pt.x,t.rect.top+pt.y};
    SetCapture(t.hwnd);
    t.pressed = GetCapture() == t.hwnd;
    if (!t.pressed) return;
    t.moving = false;
    SetCursor(LoadCursorW(nullptr,IDC_SIZEALL));
}

void MoveImage(Tile& t, POINT where) {
    if (t.moving && where.x==t.lastMouse.x && where.y==t.lastMouse.y) return;
    HWND edit = GetParent(t.hwnd);
    RECT area = WorkArea(edit);
    t.lastMouse = where;
    const bool start = !t.moving;
    if (start) {
        if (std::abs(where.x-t.rect.left-t.grab.x)<GetSystemMetrics(SM_CXDRAG) &&
            std::abs(where.y-t.rect.top-t.grab.y)<GetSystemMetrics(SM_CYDRAG)) return;
        if (GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY) return;
        auto box = Geometry(t);
        t.grab.x -= box.image.left-box.pad;
        t.grab.y -= box.image.top-box.pad;
        t.moveW = box.image.right-box.image.left+2*box.pad;
        t.moveH = box.image.bottom-box.image.top+2*box.pad;
        t.moving = true;
        POINTL a{};
        if (t.block.wrap!=Wrap::Square && Position(edit,t.block.first,a))
            CoverReference(t,edit,area,a.y);
        SetWindowPos(t.hwnd,HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
        SetTimer(t.hwnd,1,65,nullptr);
    }
    POINT drop{std::clamp(where.x-t.grab.x,area.left,std::max(area.left,area.right-t.moveW)),
               std::clamp(where.y-t.grab.y,0L,std::max(0L,area.bottom-t.moveH))};
    if (t.block.wrap==Wrap::Square) {
        if (start) t.drop={t.rect.left+t.squarePos.x,t.rect.top+t.squarePos.y};
        PreviewSquare(t,drop);
    } else {
        t.drop=drop;
        Present(t,{t.drop.x,t.drop.y,t.drop.x+t.moveW,t.drop.y+t.moveH},start);
    }
    SetCursor(LoadCursorW(nullptr,IDC_SIZEALL));
}

void FinishMove(Tile& t, bool commit) {
    if (!t.pressed) return;
    const bool moved = t.moving;
    t.pressed = t.moving = false;
    KillTimer(t.hwnd,1);
    HWND edit = GetParent(t.hwnd);
    if (GetCapture() == t.hwnd) ReleaseCapture();
    if (stopping || !IsWindow(edit)) return;
    PostMessageW(edit,refreshMsg,0,0);
    Block old = t.block;
    if (moved) {
        // A cancelled drag also needs a new placement on the next refresh.
        auto box = Geometry(t);
        t.place = true;
        t.imageLayer.buffer.reset();
        if (!commit) return;
        POINTL anchor{};
        if (!Position(edit,old.first,anchor)) return;
        auto area = WorkArea(edit);
        Block b = old;
        if (!old.width)
            b.width=std::clamp(Logical(edit,box.image.right-box.image.left),1,kMaxWidth);
        if (!old.floating && old.wrap!=Wrap::Square) {
            int room=std::max(1L,area.right-area.left-t.moveW);
            int x=t.drop.x-area.left;
            if (Side(old.wrap))
                b.wrap=x*2<=room ? Wrap::TextRight : Wrap::TextLeft;
            else b.wrap=x*3<=room ? Wrap::Above : x*3>=room*2 ? Wrap::Right : Wrap::Center;
            MoveProtected(edit,old,b,t.drop.y+std::max(1,LineHeight(edit,old)/2));
            return;
        }
        b.x = std::clamp(Logical(edit,t.drop.x-area.left),0,kMaxOffset);
        b.y = std::clamp(Logical(edit,t.drop.y-anchor.y),-kMaxOffset,kMaxOffset);
        if (old.x==b.x && old.y==b.y) return;
        ReplaceBlock(edit,old,b,false);
    } else if (commit && SameReference(edit,old)) {
        KeepScroll keep(edit);
        CHARRANGE sel{old.first,old.after};
        SendMessageW(edit,EM_EXSETSEL,0,LPARAM(&sel));
        if (old.floating)
            SetWindowPos(t.hwnd,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
}

void BeginResize(Tile& t, POINT pt) {
    HWND h = GetParent(t.hwnd);
    if (GetWindowLongPtrW(h,GWL_STYLE) & ES_READONLY) return;
    auto box = Geometry(t);
    RECT client{};
    GetClientRect(h,&client);
    t.startWidth = t.dragWidth = box.image.right-box.image.left;
    int space = client.bottom-t.rect.top-(box.image.top-box.pad);
    if (!t.block.floating) space = std::min(space,LineHeight(h,t.block)*(kResizeRows-1));
    double ratio = double(t.picture->GetWidth())/t.picture->GetHeight();
    int room = (t.block.floating ? WorkArea(h).right : t.rect.right)-t.rect.left;
    if (t.block.wrap==Wrap::Square) room-=t.squarePos.x;
    if (Side(t.block.wrap) && room>=Dips(h,310)) room-=Dips(h,158);
    t.maxWidth = std::max(t.startWidth,std::min({room-2*box.pad,
        int(std::max(1,space-2*box.pad-3)*ratio), Dips(h,kMaxWidth)}));
    t.anchor = pt;
    SetFocus(h);
    SetCapture(t.hwnd);
    t.dragging = GetCapture() == t.hwnd;
    if (!t.dragging) return;
    POINTL a{};
    if (t.block.wrap!=Wrap::Square && Position(h,t.block.first,a))
        CoverReference(t,h,WorkArea(h),a.y);
    if (t.block.wrap==Wrap::Square)
        t.drop={t.rect.left+t.squarePos.x,t.rect.top+t.squarePos.y};
    SetWindowPos(t.hwnd,HWND_TOP,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE);
    SetCursor(LoadCursorW(nullptr,IDC_SIZENWSE));
    Present(t,t.rect);
}

void MoveResize(Tile& t, POINT pt) {
    // Project the mouse motion onto the image diagonal to keep its proportions.
    double k = double(t.picture->GetHeight())/t.picture->GetWidth();
    double delta = ((pt.x-t.anchor.x) + k*(pt.y-t.anchor.y))/(1.+k*k);
    int minSide = Dips(t.hwnd,48);
    int minimum = std::min(t.maxWidth,std::max(1,int(minSide/std::max(1.,k))));
    int width = std::clamp(t.startWidth+int(std::lround(delta)),minimum,t.maxWidth);
    if (width == t.dragWidth) return;
    int previous=t.dragWidth;
    t.dragWidth = width;
    if (t.block.wrap==Wrap::Square) {
        if (!PreviewSquare(t,t.drop)) t.dragWidth=previous;
        return;
    }
    auto box = Geometry(t);
    int height = std::max<int>(t.slotHeight,box.image.bottom+box.pad);
    int outerWidth = t.block.floating ? box.image.right+box.pad : t.rect.right-t.rect.left;
    if (t.block.floating) height = box.image.bottom+box.pad;
    Present(t,{t.rect.left,t.rect.top,t.rect.left+outerWidth,t.rect.top+height});
}

void FinishResize(Tile& t, bool commit) {
    if (!t.dragging) return;
    HWND h = GetParent(t.hwnd);
    const auto box = Geometry(t);
    const int width = t.dragWidth;
    const bool changed = std::abs(width-t.startWidth) >= 2;
    t.dragging = false;
    // Keep the last preview visible until the updated marker is laid out.
    // Restoring t.rect here used to flash the old dimensions on mouse-up.
    t.place = true;
    t.imageLayer.buffer.reset();
    if (GetCapture() == t.hwnd) ReleaseCapture();
    if (stopping || !IsWindow(h)) return;
    PostMessageW(h,refreshMsg,0,0);
    if (!commit || !changed || (GetWindowLongPtrW(h,GWL_STYLE)&ES_READONLY)) return;
    // Never replace surrounding text if the document changed during capture.
    Block b = t.block;
    if (!b.floating) {
        const int step = LineHeight(h,b);
        const int extra = std::clamp(t.slotHeight-b.rows*step,-step,0);
        int dy=box.image.bottom-box.image.top;
        b.rows = std::clamp((dy+2*box.pad-extra+step-1)/step,3,kResizeRows);
        if (b.wrap==Wrap::Square) {
            POINTL origin{};
            if (!Position(h,b.first,origin)) return;
            b.x=std::max(0,Logical(h,t.squarePos.x));
            b.y=Logical(h,t.rect.top+t.squarePos.y-origin.y);
        }
    }
    b.width = std::clamp(MulDiv(width,96,std::max(96u,GetDpiForWindow(h))),1,kMaxWidth);
    ReplaceBlock(h,t.block,b);
}

void TileCursor(Tile& t, POINT pt) {
    if (t.pressed) { SetCursor(LoadCursorW(nullptr,IDC_SIZEALL)); return; }
    if (!t.dragging && Inside(LayoutButton(t),pt)) {
        SetCursor(LoadCursorW(nullptr,IDC_HAND)); return;
    }
    const auto box = Geometry(t);
    auto id = (t.dragging || Inside(box.grip,pt,3)) ? IDC_SIZENWSE :
              (Inside(box.image,pt,3) ? IDC_SIZEALL : IDC_IBEAM);
    SetCursor(LoadCursorW(nullptr,id));
}

LRESULT CALLBACK TileProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                          UINT_PTR id, DWORD_PTR data) {
    auto& tile = *reinterpret_cast<Tile*>(data);
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            if (tile.imageLayer.layered) { ValidateRect(hwnd,nullptr); return 0; }
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd,&ps);
            if (dc) Paint(tile,dc);
            EndPaint(hwnd,&ps);
            return 0;
        }
        case WM_PRINTCLIENT: Paint(tile,HDC(wp)); return 0;
        case WM_SETCURSOR: {
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd,&pt);
            TileCursor(tile,pt);
            return TRUE;
        }
        case WM_MOUSEMOVE: {
            POINT pt = MousePoint(lp);
            if (tile.pickingText && tile.flow) {
                HWND edit=GetParent(hwnd);
                LONG at=HitText(*tile.flow,pt);
                SendMessageW(edit,EM_SETSEL,tile.textOrigin,at);
                return 0;
            }
            if (tile.pressed) {
                MapWindowPoints(hwnd,GetParent(hwnd),&pt,1);
                MoveImage(tile,pt);
                return 0;
            }
            if (tile.dragging) {
                MoveResize(tile,pt);
            } else {
                auto box = Geometry(tile);
                bool hover = Inside(box.image,pt,4) || Inside(box.grip,pt,3);
                if (tile.hover != hover) {
                    tile.hover = hover;
                    if (hover) {
                        TRACKMOUSEEVENT event{sizeof(event),TME_LEAVE,hwnd,0};
                        TrackMouseEvent(&event);
                    }
                    RepaintTile(tile);
                }
            }
            TileCursor(tile,pt);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (tile.hover) {
                tile.hover = false;
                RepaintTile(tile);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            const HWND edit = GetParent(hwnd);
            const POINT pt = MousePoint(lp);
            const auto box = Geometry(tile);
            if (Inside(LayoutButton(tile),pt)) {
                ShowLayoutAtButton(tile);
                return 0;
            }
            if (Inside(box.grip,pt,3)) {
                BeginResize(tile,pt);
                return 0;
            }
            if (Inside(box.image,pt,4)) {
                PressImage(tile,pt);
                return 0;
            }
            if (tile.flow) {
                LONG at=HitText(*tile.flow,pt);
                SetFocus(edit);
                tile.textOrigin=at;
                SetCapture(hwnd);
                tile.pickingText=GetCapture()==hwnd;
                KeepScroll keep(edit);
                SendMessageW(edit,EM_SETSEL,at,at);
                return 0;
            }
            CHARRANGE sel{tile.block.after,tile.block.after};
            SetFocus(edit);
            SendMessageW(edit,EM_EXSETSEL,0,LPARAM(&sel));
            return 0;
        }
        case WM_LBUTTONUP:
            if (tile.pickingText) {
                tile.pickingText=false;
                if (GetCapture()==hwnd) ReleaseCapture();
                return 0;
            }
            if (tile.pressed) {
                POINT pt = MousePoint(lp);
                MapWindowPoints(hwnd,GetParent(hwnd),&pt,1);
                MoveImage(tile,pt);
                FinishMove(tile,true);
            } else if (tile.dragging) {
                MoveResize(tile,MousePoint(lp));
                FinishResize(tile,true);
            }
            return 0;
        case WM_CANCELMODE: case WM_CAPTURECHANGED:
            tile.pickingText=false;
            if (tile.pressed) FinishMove(tile,false);
            if (tile.dragging) FinishResize(tile,false);
            return 0;
        case WM_TIMER:
            if (wp==kGifTimer) {
                GifTick(tile);
                return 0;
            }
            if (wp == 1 && tile.moving) {
                auto edit = GetParent(hwnd);
                auto r = WorkArea(edit);
                int edge = Dips(edit,24);
                int dy = tile.lastMouse.y < edge ? -1 :
                         (tile.lastMouse.y > r.bottom-edge ? 1 : 0);
                if (dy) SendMessageW(edit,EM_LINESCROLL,0,dy);
                return 0;
            }
            break;
        case WM_MOUSEWHEEL:
            if (tile.moving) {
                SendMessageW(GetParent(hwnd),WM_MOUSEWHEEL,wp,lp);
                return 0;
            }
            break;
        case WM_RBUTTONDOWN: return 0;
        case WM_RBUTTONUP: {
            POINT pt=MousePoint(lp);
            if (Inside(Geometry(tile).image,pt,5)) {
                ClientToScreen(hwnd,&pt);
                ShowLayout(tile,pt);
            } else if (tile.flow) {
                HWND edit=GetParent(hwnd);
                LONG at=HitText(*tile.flow,pt);
                auto sel=Selection(edit);
                if (at<sel.cpMin || at>sel.cpMax) SendMessageW(edit,EM_SETSEL,at,at);
                ClientToScreen(hwnd,&pt);
                SendMessageW(edit,WM_CONTEXTMENU,WPARAM(edit),MAKELPARAM(pt.x,pt.y));
            }
            return 0;
        }
        case WM_CONTEXTMENU:
            if (lp==-1) ShowLayoutAtButton(tile);
            else ShowLayout(tile,MousePoint(lp));
            return 0;
        case WM_LBUTTONDBLCLK: {
            auto box = Geometry(tile);
            if (Inside(box.grip,MousePoint(lp),3)) {
                BeginResize(tile,MousePoint(lp));
                return 0;
            }
            if (!Inside(box.image,MousePoint(lp))) return 0;
            const wstring path = folder + L"\\" + tile.block.name;
            ShellExecuteW(GetAncestor(hwnd,GA_ROOT), L"open",path.c_str(),
                          nullptr,nullptr,SW_SHOWNORMAL);
            return 0;
        }
        case WM_NCDESTROY:
            KillTimer(hwnd,kGifTimer);
            RemovePropW(hwnd,kTileProp);
            tile.dragging = tile.moving = tile.pressed = false;
            tile.hwnd = nullptr;
            RemoveWindowSubclass(hwnd,TileProc,id);
            break;
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}

using Tiles = std::vector<std::unique_ptr<Tile>>;
struct Editor {
    Tiles tiles;
    bool queued = false, busy = false, pasting = false, swallowChar = false;
    bool dirty = true;
    LONG indexed = -1;
    std::vector<Block> floats;
};

// The reference can scroll off screen while a floating image is still in
// view. Find those references after edits, not on every frame of a drag.
void FindFloats(HWND h, Editor& e, LONG count) {
    if (!e.dirty && count == e.indexed) return;
    e.floats.clear();
    if (count <= 131072) {
        for (auto& b : Blocks(h,0,count))
            if (b.floating || b.wrap==Wrap::Square) e.floats.push_back(std::move(b));
    } else {
        // Native search avoids copying a large log into the mod.
        wchar_t token[] = L"npimg-";
        FINDTEXTEXW ft{{0,count},token,{}};
        while (ft.chrg.cpMin < count) {
            LONG at = LONG(SendMessageW(h,EM_FINDTEXTEXW,FR_DOWN|FR_MATCHCASE,LPARAM(&ft)));
            if (at < ft.chrg.cpMin || ft.chrgText.cpMax<=at) break;
            for (auto& b : Blocks(h,std::max(0L,at-1),kRange+1)) {
                if ((b.floating || b.wrap==Wrap::Square) && b.first==at) {
                    e.floats.push_back(std::move(b));
                    break;
                }
            }
            ft.chrg.cpMin = ft.chrgText.cpMax;
        }
    }
    e.indexed = count;
    e.dirty = false;
}

RECT FloatRect(HWND h, const Tile& t, RECT area, LONG anchor, LONG docTop,
               LONG docBottom) {
    const int w = area.right-area.left;
    const int margin = std::min({Dips(h,9),w/4,int(area.bottom)/4});
    const double ratio = double(t.picture->GetHeight())/t.picture->GetWidth();
    const int room = std::max(1,int(area.bottom)-2*margin);
    int width = std::max(1,std::min({Dips(h,t.block.width),w-2*margin,int(room/ratio)}));
    int height = std::max(1,int(std::lround(width*ratio)));
    width += 2*margin;
    height += 2*margin;
    LONG x = std::min(area.left+Dips(h,t.block.x),area.right-width);
    LONG y = std::clamp(anchor+Dips(h,t.block.y),docTop,std::max(docTop,docBottom-height));
    return {x,y,x+width,y+height};
}

void Refresh(HWND h, Editor& editor) {
    for (auto& t : editor.tiles)
        if (t && (t->dragging || (t->pressed && !t->moving))) return;
    RECT client{}, area{};
    GetClientRect(h,&client);
    if (!IsWindowVisible(h) || client.right <= 1 || client.bottom <= 1) {
        editor.tiles.clear();
        return;
    }
    SendMessageW(h,EM_GETRECT,0,LPARAM(&area));
    if (area.right <= area.left) area = client;
    POINTL p1{area.left,area.top}, p2{area.right-1,area.bottom-1};
    LONG first = LONG(SendMessageW(h,EM_CHARFROMPOS,0,LPARAM(&p1)));
    LONG last = LONG(SendMessageW(h,EM_CHARFROMPOS,0,LPARAM(&p2)));
    LONG start = std::max(0L,first-kRange*2);
    GETTEXTLENGTHEX size{GTL_NUMCHARS,1200};
    LONG count = LONG(SendMessageW(h,EM_GETTEXTLENGTHEX,WPARAM(&size),0));
    FindFloats(h,editor,count);
    auto blocks = Blocks(h,start,std::clamp<LONG>(last-start+2*kRange,1024,131072));
    std::erase_if(blocks,[](const Block& b){return b.floating || b.wrap==Wrap::Square;});
    blocks.insert(blocks.end(),editor.floats.begin(),editor.floats.end());
    if (!editor.floats.empty() && blocks.size()>1) {
        // Keep text layouts in reading order. Only front images overlap them.
        std::sort(blocks.begin(),blocks.end(),[](const Block& a,const Block& b) {
            return a.floating!=b.floating ? !a.floating : a.first<b.first;
        });
    }
    auto work = WorkArea(h);
    POINT scroll{};
    SendMessageW(h,EM_GETSCROLLPOS,0,LPARAM(&scroll));
    LONG docTop = -std::max(0L,scroll.y);
    LONG docBottom = docTop+client.bottom;
    POINTL lastPt{};
    if (!editor.floats.empty() && Position(h,count,lastPt))
        docBottom = std::max(docBottom,lastPt.y+Dips(h,20));
    auto sel = Selection(h);
    BOOL dark = FALSE;
    DwmGetWindowAttribute(GetAncestor(h,GA_ROOT),20,&dark,sizeof(dark));
    Tiles next;
    Tile* held = nullptr;
    Tile* dropped = nullptr;
    bool restack = false;
    for (auto& old : editor.tiles) {
        if (old && old->moving) {
            held = old.get();
            POINTL p{};
            if (held->block.wrap==Wrap::Square) {
                POINT drop{std::clamp(held->lastMouse.x-held->grab.x,work.left,
                                      std::max(work.left,work.right-held->moveW)),
                           std::clamp(held->lastMouse.y-held->grab.y,0L,
                                      std::max(0L,work.bottom-held->moveH))};
                PreviewSquare(*held,drop);
            } else if (Position(h,held->block.first,p)) CoverReference(*held,h,work,p.y);
            next.push_back(std::move(old));
            break;
        }
    }
    for (const auto& b : blocks) {
        if (held && held->block.first==b.first) continue;
        POINTL a{}, z{};
        if (!Position(h,b.first,a) || !Position(h,b.after,z)) continue;
        bool square=b.wrap==Wrap::Square;
        if (!b.floating && (a.y >= client.bottom+(square?std::clamp(-Dips(h,b.y),0,8192):0) ||
                            (z.y<=0 && !Side(b.wrap) && !square) ||
                            ((square || Side(b.wrap)) && z.y < -8192) || z.y-a.y < 4 ||
                            z.y-a.y > 16384)) continue;
        if (b.floating) {
            LONG top = a.y+Dips(h,b.y);
            if ((a.y>=client.bottom || z.y<0) &&
                (top>=client.bottom || top < -client.bottom) &&
                top>=docTop && top<docBottom) continue;
        }
        if ((sel.cpMin > b.first && sel.cpMin < b.after) ||
            (sel.cpMax > b.first && sel.cpMax < b.after)) continue;
        RECT bounds{std::max(0L,area.left),a.y,std::min(client.right,area.right),z.y};
        if (bounds.right-bounds.left < 8) continue;
        std::unique_ptr<Tile> t;
        for (auto& prev : editor.tiles)
            if (prev && prev->block.name==b.name && prev->block.first==b.first) {
                t=std::move(prev); break;
            }
        if (!t) for (auto& prev : editor.tiles)
            if (prev && prev->block.name==b.name) { t=std::move(prev); break; }
        if (!t) {
            t = std::make_unique<Tile>();
            t->picture = Preview(b.name,t->gif);
        }
        bool modeChanged = t->block.floating != b.floating || t->block.wrap != b.wrap ||
                           t->block.width!=b.width;
        t->block = b;
        if (!t->picture) continue;
        if (b.floating) {
            bounds = FloatRect(h,*t,work,a.y,docTop,docBottom);
            if ((bounds.top>=client.bottom || bounds.bottom<=0) &&
                (a.y>=client.bottom || z.y<0)) continue;
        }
        if (!t->hwnd) {
            t->hwnd = t->imageLayer.create(h,L"Imagem da nota");
            if (!t->hwnd || !SetWindowSubclass(t->hwnd,TileProc,1,DWORD_PTR(t.get()))) continue;
            if (!SetPropW(t->hwnd,kTileProp,t.get())) continue;
            ScheduleGif(*t);
        }
        bool selected = sel.cpMin <= b.first && sel.cpMax >= b.after;
        bool changed = t->selected != selected || t->dark != bool(dark) || modeChanged ||
                       t->place || !t->imageLayer.ready;
        bool colorChanged = t->dark != bool(dark);
        t->selected = selected;
        t->dark = dark;
        int slot=bounds.bottom-bounds.top;
        if (t->slotHeight!=slot) changed=true;
        t->slotHeight=slot;
        if (square) {
            // A paragraph already shown by a neighboring layout must never
            // be projected a second time when this image is dragged upward.
            t->wrapFloor=0;
            for (const auto& other:next) {
                if (other->block.first>=b.first || !other->flow) continue;
                const auto& f=*other->flow;
                t->wrapFloor=std::max(t->wrapFloor,f.native(int(f.text.size())));
            }
            POINT desired{Dips(h,b.x),Dips(h,b.y)};
            if (!PrepareSquare(h,*t,bounds,count,sel,desired,changed)) {
                // If metrics are unavailable, keep the document readable.
                changed=changed || bool(t->flow);
                t->flow.reset();
                t->squarePos={std::clamp<LONG>(desired.x,0,
                    std::max(0L,bounds.right-bounds.left-Dips(h,b.width)-Dips(h,18))),0};
            }
        } else if (PrepareFlow(h,*t,bounds,count,sel)) changed=true;
        if (!b.floating && (bounds.bottom<=0 || bounds.top>=client.bottom)) continue;
        if (t->place && b.floating) dropped = t.get();
        if (b.floating) CoverReference(*t,h,work,a.y,colorChanged);
        if (changed || !EqualRect(&t->rect,&bounds)) {
            if (t->place || !t->imageLayer.ready || modeChanged) restack = true;
            t->place = false;
            t->rect = bounds;
            Present(*t,bounds,changed);
        }
        if (!b.floating && t->cover) {
            DestroyWindow(t->cover);
            t->coverRect = {};
        }
        next.push_back(std::move(t));
        if (next.size() >= 64) break;
    }
    if (restack) {
        constexpr UINT flags = SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE;
        for (auto& t : next) if (t->block.floating && !t->selected)
            SetWindowPos(t->hwnd,HWND_TOP,0,0,0,0,flags);
        for (auto& t : next) if (t->block.floating && t->selected)
            SetWindowPos(t->hwnd,HWND_TOP,0,0,0,0,flags);
        if (dropped) SetWindowPos(dropped->hwnd,HWND_TOP,0,0,0,0,flags);
        if (held) SetWindowPos(held->hwnd,HWND_TOP,0,0,0,0,flags);
    }
    editor.tiles = std::move(next);
}

void Queue(HWND h, Editor& e) {
    if (!e.queued && !e.busy && !stopping)
        e.queued = PostMessageW(h,refreshMsg,0,0) != FALSE;
}

bool BlockKey(HWND h, UINT key) {
    if (GetKeyState(VK_CONTROL)<0 || GetKeyState(VK_SHIFT)<0 ||
        GetKeyState(VK_MENU)<0) return false;
    const auto sel = Selection(h);
    if (sel.cpMin != sel.cpMax) return false;
    const bool back = key == VK_BACK || key == VK_LEFT || key == VK_UP;
    const bool erase = key == VK_DELETE || key == VK_BACK;
    if (erase && (GetWindowLongPtrW(h,GWL_STYLE)&ES_READONLY)) return false;
    for (const auto& b : Blocks(h,std::max(0L,sel.cpMin-2*kRange),4*kRange)) {
        if ((back ? b.after : b.first) != sel.cpMin) continue;
        if (erase) {
            CHARRANGE range{b.first,b.after};
            SendMessageW(h,EM_EXSETSEL,0,LPARAM(&range));
            SendMessageW(h,EM_REPLACESEL,TRUE,LPARAM(L""));
        } else {
            LONG pos = back ? b.first : b.after;
            SendMessageW(h,EM_SETSEL,pos,pos);
            SendMessageW(h,EM_SCROLLCARET,0,0);
        }
        return true;
    }
    return false;
}

LRESULT CALLBACK EditorProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, DWORD_PTR) {
    auto e = static_cast<Editor*>(GetPropW(h,kProp));
    if (msg == WM_NCDESTROY || msg == stopMsg) {
        RemovePropW(h,kProp);
        delete e;
        if (msg == stopMsg) return 0;
        return DefSubclassProc(h,msg,wp,lp);
    }
    if (stopping) return DefSubclassProc(h,msg,wp,lp);
    if (msg == startMsg) {
        if (!e) {
            auto state = std::make_unique<Editor>();
            if (!SetPropW(h,kProp,state.get())) return 0;
            e = state.release();
        }
        Queue(h,*e);
        return 0;
    }
    if (!e) return DefSubclassProc(h,msg,wp,lp);
    if ((msg==WM_KEYDOWN || msg==WM_SYSKEYDOWN) && wp=='G' &&
        GetKeyState(VK_CONTROL)<0 && GetKeyState(VK_MENU)<0 && GetKeyState(VK_SHIFT)>=0 &&
        !(GetWindowLongPtrW(h,GWL_STYLE)&ES_READONLY)) {
        if (!(lp&(1L<<30)) && !e->pasting) {
            e->pasting=true;
            try { ChooseGif(h); } catch (...) {}
            if (GetPropW(h,kProp)==e) { e->pasting=false; e->dirty=true; Queue(h,*e); }
        }
        return 0;
    }
    if (msg==WM_KEYDOWN && (wp==VK_APPS ||
        (wp==VK_F10 && GetKeyState(VK_SHIFT)<0))) {
        auto sel=Selection(h);
        for (const auto& t:e->tiles) if (t && sel.cpMin==t->block.first &&
            sel.cpMax==t->block.after) {
            ShowLayoutAtButton(*t);
            return 0;
        }
    }
    if (msg==WM_KEYDOWN && (wp==VK_UP || wp==VK_DOWN || wp==VK_HOME || wp==VK_END) &&
        GetKeyState(VK_SHIFT)>=0 && GetKeyState(VK_CONTROL)>=0 && GetKeyState(VK_MENU)>=0) {
        auto sel=Selection(h);
        for (const auto& t:e->tiles) {
            if (!t || !t->flow || sel.cpMin!=sel.cpMax) continue;
            auto& f=*t->flow;
            int i=int(f.lines.size())-1;
            LONG offset=f.local(sel.cpMin);
            if (offset<0 || offset>LONG(f.text.size())) continue;
            while (i>0 && f.lines[i].start>offset) --i;
            const auto& r=f.lines[i];
            if (offset>r.start+r.length) continue;
            LONG at=-1;
            if (wp==VK_HOME) at=f.native(r.start);
            else if (wp==VK_END) at=f.native(r.start+r.length);
            else {
                int delta=wp==VK_UP ? -1 : 1;
                int dest=i+delta;
                while (dest>=0 && dest<int(f.lines.size()) && f.lines[dest].y==r.y)
                    dest+=delta;
                if (dest>=0 && dest<int(f.lines.size())) {
                    auto& next=f.lines[dest];
                    at=HitText(f,{r.x+r.widths[offset-r.start],next.y});
                }
            }
            if (at>=0) {
                SendMessageW(h,EM_SETSEL,at,at);
                return 0;
            }
        }
    }
    if (msg == WM_KEYDOWN || msg == WM_CANCELMODE ||
        msg == WM_KILLFOCUS || msg == WM_SIZE || msg == WM_MOUSEWHEEL ||
        msg == WM_VSCROLL || msg == WM_SHOWWINDOW || msg == WM_SETTEXT ||
        msg == EM_REPLACESEL || msg == WM_PASTE || msg == EM_UNDO || msg == EM_REDO) {
        for (auto& t : e->tiles) {
            if (t && (t->pressed || t->dragging)) {
                if (t->moving && (msg==WM_MOUSEWHEEL || msg==WM_VSCROLL)) break;
                if (t->pressed) FinishMove(*t,false);
                else FinishResize(*t,false);
                if (msg == WM_KEYDOWN && wp == VK_ESCAPE) return 0;
                break;
            }
        }
    }
    if (msg == refreshMsg) {
        e->queued = false;
        if (!e->busy) {
            e->busy = true;
            try { Refresh(h,*e); } catch (...) { e->tiles.clear(); }
            e->busy = false;
        }
        return 0;
    }
    if (msg == WM_KEYDOWN) e->swallowChar = false;
    switch(msg) {
        case WM_KEYDOWN: case WM_CHAR: case WM_PASTE: case WM_CUT: case WM_CLEAR:
        case WM_UNDO: case WM_SETTEXT: case EM_REPLACESEL: case EM_SETTEXTEX:
        case EM_UNDO: case EM_REDO: case EM_STREAMIN: case WM_IME_COMPOSITION:
        case WM_SETFOCUS: case WM_SHOWWINDOW:
            e->dirty = true;
            break;
    }
    if (msg == WM_CHAR && e->swallowChar && (wp == 22 || wp == VK_BACK)) {
        e->swallowChar = false;
        return 0;
    }
    const bool ctrlV = msg == WM_KEYDOWN && wp == 'V' &&
                       GetKeyState(VK_CONTROL)<0 && GetKeyState(VK_MENU)>=0;
    if (!e->pasting && (ctrlV || msg == WM_PASTE || (msg == WM_CHAR && wp == 22))
        && GetKeyState(VK_SHIFT)>=0) {
        e->pasting = true;
        bool done = false;
        try { done = Paste(h); } catch (...) {}
        if (GetPropW(h,kProp) != e) return 0;
        e->pasting = false;
        if (done) {
            e->swallowChar = ctrlV;
            Queue(h,*e);
            return 0;
        }
    }
    if (msg == WM_KEYDOWN && (wp == VK_BACK || wp == VK_DELETE ||
        wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN)
        && BlockKey(h,UINT(wp))) {
        e->swallowChar = wp == VK_BACK;
        Queue(h,*e);
        return 0;
    }
    switch (msg) {
        case WM_PAINT: case WM_SIZE: case WM_SHOWWINDOW: case WM_KEYDOWN:
        case WM_SETFOCUS: case WM_KILLFOCUS: case WM_LBUTTONUP: case WM_CHAR: case WM_MOUSEWHEEL:
        case WM_HSCROLL: case WM_VSCROLL: case WM_SETTINGCHANGE: case WM_THEMECHANGED:
        case WM_PASTE: case WM_CUT: case WM_CLEAR: case WM_UNDO: case WM_SETTEXT:
        case EM_SETSEL: case EM_EXSETSEL: case EM_REPLACESEL: case EM_SETTEXTEX:
        case EM_STREAMIN: case EM_SETZOOM: case EM_UNDO: case EM_REDO:
        case EM_LINESCROLL: case EM_SETSCROLLPOS: case EM_SCROLLCARET:
            Queue(h,*e);
            break;
    }
    return DefSubclassProc(h,msg,wp,lp);
}

bool IsEditor(HWND h) {
    WCHAR name[64]{};
    return (GetWindowLongPtrW(h,GWL_STYLE)&ES_MULTILINE) &&
           GetClassNameW(h,name,64) && !_wcsnicmp(name,L"RichEdit",8);
}

void Attach(HWND h) {
    if (stopping || !IsEditor(h) || GetPropW(h,kProp)) return;
    if (WindhawkUtils::SetWindowSubclassFromAnyThread(h,EditorProc,0))
        SendMessageW(h,startMsg,0,0);
}

BOOL CALLBACK VisitChild(HWND h, LPARAM detach) {
    if (detach) {
        if (IsEditor(h) || GetPropW(h,kProp)) {
            SendMessageW(h,stopMsg,0,0);
            WindhawkUtils::RemoveWindowSubclassFromAnyThread(h,EditorProc);
        }
    } else Attach(h);
    return TRUE;
}

BOOL CALLBACK VisitTop(HWND h, LPARAM detach) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h,&pid);
    if (pid == GetCurrentProcessId()) EnumChildWindows(h,VisitChild,detach);
    return TRUE;
}

decltype(&CreateWindowExW) originalCreate;
HWND WINAPI NewWindow(DWORD ex, LPCWSTR cls, LPCWSTR text, DWORD style,
                      int x,int y,int w,int h,HWND parent,HMENU menu,
                      HINSTANCE instance,LPVOID param) {
    auto hwnd = originalCreate(ex,cls,text,style,x,y,w,h,parent,menu,instance,param);
    if (hwnd && (style & WS_CHILD) && (style & ES_MULTILINE)) Attach(hwnd);
    return hwnd;
}
} // namespace

BOOL Wh_ModInit() {
    startMsg = RegisterWindowMessageW(L"NotepadImages.Initialize." WH_MOD_ID);
    refreshMsg = RegisterWindowMessageW(L"NotepadImages.Refresh." WH_MOD_ID);
    stopMsg = RegisterWindowMessageW(L"NotepadImages.Stop." WH_MOD_ID);
    if (!startMsg || !refreshMsg || !stopMsg || !InitStorage()) return FALSE;
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&gdiToken,&input,nullptr) != Gdiplus::Ok) return FALSE;
    if (!WindhawkUtils::SetFunctionHook(CreateWindowExW,NewWindow,&originalCreate)) {
        Gdiplus::GdiplusShutdown(gdiToken);
        return FALSE;
    }
    return TRUE;
}
void Wh_ModAfterInit() { EnumWindows(VisitTop,FALSE); }
void Wh_ModBeforeUninit() {
    stopping = true;
    EnumWindows(VisitTop,TRUE);
}
void Wh_ModUninit() { Gdiplus::GdiplusShutdown(gdiToken); }
