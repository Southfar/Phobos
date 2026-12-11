#include <CCINIClass.h>
#include <CCFileClass.h>
#include <MouseClass.h>
#include <WWMouseClass.h>
#include <FileFormats/SHP.h>
#include <Utilities/RasterImage.h>
#include <Utilities/Patch.h>
#include <Utilities/Debug.h>
#include <Utilities/FrameSequences.h>
#include <Ext/Infantry/Body.h>
#include <TacticalClass.h>
#include <HouseClass.h>
#include <StageClass.h>
#include <cmath>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

// The engine has a single live software cursor. These are presentation
// definitions; the native Action and MouseCursorType values remain intact.
namespace CursorDefinitions
{
	namespace
	{
		constexpr int NativeCount = 86;
		constexpr int MaxFrames = 256;
		constexpr int MaxSize = 192;
		constexpr int Sentinel = 0x100000;
		constexpr int SlotStride = 2 * MaxFrames;
		constexpr const char* NativeNames[NativeCount] = {
			"Default","Move_N","Move_NE","Move_E","Move_SE","Move_S","Move_SW","Move_W","Move_NW",
			"NoMove_N","NoMove_NE","NoMove_E","NoMove_SE","NoMove_S","NoMove_SW","NoMove_W","NoMove_NW",
			"Select","Move","NoMove","Attack","AttackOutOfRange","Protect","DesolatorDeploy","Cursor_18",
			"Enter","NoEnter","Deploy","NoDeploy","Cursor_1D","Sell","SellUnit","NoSell","Repair",
			"EngineerRepair","NoRepair","Waypoint","Disguise","IvanBomb","MindControl","RemoveSquid",
			"Crush","SpyTech","SpyPower","Cursor_2C","GIDeploy","Cursor_2E","ParaDrop","Cursor_30",
			"CloseWaypoint","LightningStorm","Detonate","Demolish","Nuke","Cursor_36","Power","Cursor_38",
			"IronCurtain","Chronosphere","Disarm","Disallowed","Scroll","Scroll_ESW","Scroll_SW",
			"Scroll_NSW","Scroll_NW","Scroll_NEW","Scroll_NE","Scroll_NES","Scroll_ES","Protect2",
			"AttackOutOfRange2","Cursor_48","InfantryAbsorb","NoMindControl","Cursor_4B","Cursor_4C",
			"Cursor_4D","Beacon","ForceShield","NoForceShield","GeneticMutator","AirStrike",
			"PsychicDominator","PsychicReveal","SpyPlane"
		};

		struct Definition
		{
			std::string Name, Image, Mini, Hotspot;
			int Native = -1, Start = -1, Count = -1, Rate = -1;
			int CellW = 0, CellH = 0, Scale = 100;
			struct Frame
			{
				SHPStruct* Shape = nullptr;
				Point2D Hot { 0, 0 };
			};
			std::map<int, Frame> Frames;
			FrameSequences::Data SequenceFrames;
			FrameSequences::Playback Playback;
		};

		using DrawFn = void(__thiscall*)(WWMouseClass*, const Point2D&, const SHPStruct*, int);
		DrawFn OriginalDraw = nullptr;
		std::array<MouseCursor, NativeCount> Original {};
		std::array<Definition*, NativeCount> Bound {};
		std::array<Definition*, NativeCount> MiniBound {};
		std::map<std::string, Definition> Registry;
		// A native mouse thread may still hold the last image pointer after
		// reloading rules. Never free published shape storage during play.
		std::vector<std::unique_ptr<BYTE[]>> Published;
		bool CapturedNative = false;
		Point2D LastMouse {0,0};
		unsigned LastMotion=0;
		int MouseFacing=0;
		bool HaveMouse=false;
		int LastSlot=-1;

		std::string Lower(std::string s)
		{
			for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			return s;
		}

		std::string Read(CCINIClass* ini, const char* section, const char* key)
		{
			char value[512] {};
			ini->ReadString(section, key, "", value, sizeof(value));
			return value;
		}

		int NativeIndex(const std::string& value)
		{
			if (value.empty()) return -1;
			for (int i = 0; i < NativeCount; ++i)
				if (!_stricmp(value.c_str(), NativeNames[i])) return i;
			char* end = nullptr;
			const auto n = std::strtol(value.c_str(), &end, 0);
			return end && !*end && n >= 0 && n < NativeCount ? static_cast<int>(n) : -1;
		}

		bool ReadBytes(const char* name, std::vector<BYTE>& bytes)
		{
			CCFileClass file(name);
			if (!file.Exists() || !file.Open(FileAccessMode::Read)) return false;
			const int length = file.GetFileSize();
			if (length <= 0 || length > 16 * 1024 * 1024) { file.Close(); return false; }
			bytes.resize(length);
			const int read = file.ReadBytes(bytes.data(), length);
			file.Close();
			return read == length;
		}

		unsigned U16(const BYTE* p) { return unsigned(p[0]) | unsigned(p[1]) << 8; }
		unsigned U32(const BYTE* p) { return U16(p) | U16(p + 2) << 16; }
		void W16(BYTE* p, unsigned v) { p[0] = BYTE(v); p[1] = BYTE(v >> 8); }
		void W32(BYTE* p, unsigned v) { W16(p,v); W16(p+2,v>>16); }

		struct Indexed
		{
			int W = 0, H = 0;
			int HotX = -1, HotY = -1;
			std::vector<BYTE> Pixels;
		};

		bool Dimensions(int w, int h)
		{
			return w > 0 && h > 0 && w <= MaxSize && h <= MaxSize;
		}

		// A native mouse frame is an uncompressed 8-bit indexed SHP frame.
		// Accept raw frames and the usual per-scanline zero-run SHP encoding.
		bool ReadShape(const Definition& d, int frame, Indexed& out)
		{
			std::vector<BYTE> b;
			if (!ReadBytes(d.Image.c_str(), b) || b.size() < 8) return false;
			const int w = U16(b.data()+2), h = U16(b.data()+4), count = U16(b.data()+6);
			if (!Dimensions(w,h) || frame < 0 || frame >= count ||
				8u + 24u * count > b.size()) return false;
			const auto f = b.data() + 8 + 24 * frame;
			const int x = U16(f), y = U16(f+2), fw = U16(f+4), fh = U16(f+6);
			const auto flags = U16(f+8), offset = U32(f+20);
			if (x > w || y > h || fw > w-x || fh > h-y) return false;
			out.W=w; out.H=h; out.Pixels.assign(size_t(w)*h,0);
			if (!fw || !fh) return true;
			if (!offset || offset >= b.size() || offset < 8u+24u*count || (flags & ~3u)) return false;
			size_t p = offset;
			for (int row=0; row<fh; ++row)
			{
				auto dst=out.Pixels.data()+size_t(y+row)*w+x;
				if (!(flags&2))
				{
					if (p+fw>b.size()) return false;
					std::memcpy(dst,b.data()+p,fw); p+=fw;
					continue;
				}
				if (p+2>b.size()) return false;
				const unsigned length=U16(b.data()+p);
				if (length<2 || p+length>b.size()) return false;
				const size_t end=p+length;
				p+=2;
				int col=0;
				while (p<end && col<fw)
				{
					const BYTE v=b[p++];
					if (v) dst[col++]=v;
					else
					{
						if (p>=end) return false;
						const int run=b[p++];
						if (!run || run>fw-col) return false;
						col+=run;
					}
				}
				if (p!=end || col!=fw) return false;
			}
			return true;
		}

		bool Quantize(const BYTE* rgba, int pitch, int w, int h, Indexed& out)
		{
			std::vector<BYTE> palette;
			if (!rgba || !Dimensions(w,h) || !ReadBytes("MOUSEPAL.PAL",palette) || palette.size()<768)
				return false;
			out.W=w; out.H=h; out.Pixels.resize(size_t(w)*h);
			for (int y=0;y<h;++y) for (int x=0;x<w;++x)
			{
				const auto src=rgba+y*pitch+x*4;
				if (src[3]<128) { out.Pixels[size_t(y)*w+x]=0; continue; }
				int best=1, distance=0x7fffffff;
				for(int i=1;i<256;++i)
				{
					const int r=int(src[0])-int(palette[3*i])*4;
					const int g=int(src[1])-int(palette[3*i+1])*4;
					const int b=int(src[2])-int(palette[3*i+2])*4;
					const int diff=r*r+g*g+b*b;
					if(diff<distance) {distance=diff;best=i;}
				}
				out.Pixels[size_t(y)*w+x]=static_cast<BYTE>(best);
			}
			return true;
		}

		bool ReadRaster(const Definition& d, int frame, Indexed& out)
		{
			if (!RasterImage::IsSupported(d.Image.c_str())) return false;
			const auto image=RasterImage::Pixels(d.Image.c_str());
			if (!image.RGBA) return false;
			int w=image.Width,h=image.Height,x=0,y=0;
			if(d.CellW>0 && d.CellH>0)
			{
				w=d.CellW; h=d.CellH;
				const int cols=image.Width/w, rows=image.Height/h;
				if (!cols || !rows || frame<0 || frame>=cols*rows) return false;
				x=(frame%cols)*w;y=(frame/cols)*h;
			}
			else if(frame!=0) return false;
			return Quantize(image.RGBA+(size_t(y)*image.Width+x)*4,image.Width*4,w,h,out);
		}

		// Use Windows' cursor/icon decoder on loose CUR/ICO/ANI files. For
		// ANI, frame is the animation step supplied to DrawIconEx.
		bool ReadWindows(const Definition& d,int frame,Indexed& out)
		{
			const auto dot=d.Image.find_last_of('.');
			const auto ext=Lower(d.Image.substr(dot));
			const bool icon=ext==".ico", ani=ext==".ani";
			if (!ani && frame!=0) return false;
			HICON handle=icon
				? static_cast<HICON>(LoadImageA(nullptr,d.Image.c_str(),IMAGE_ICON,0,0,LR_LOADFROMFILE))
				: reinterpret_cast<HICON>(LoadCursorFromFileA(d.Image.c_str()));
			if (!handle) return false;
			ICONINFO info {};
			bool ok=false;
			if (GetIconInfo(handle,&info))
			{
				BITMAP bitmap {};
				const auto bmp=info.hbmColor?info.hbmColor:info.hbmMask;
				if (bmp && GetObjectA(bmp,sizeof(bitmap),&bitmap))
				{
					const int w=bitmap.bmWidth,h=info.hbmColor?bitmap.bmHeight:bitmap.bmHeight/2;
					if (Dimensions(w,h))
					{
						BITMAPINFO bi {};
						bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
						bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
						bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
						bi.bmiHeader.biCompression=BI_RGB;
						void* bits=nullptr;
						HDC dc=CreateCompatibleDC(nullptr);
						HBITMAP dib=dc?CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0):nullptr;
						if (dib && bits)
						{
							auto old=SelectObject(dc,dib);
							if (old && old!=HGDI_ERROR)
							{
								const size_t size=size_t(w)*h*4;
								std::vector<BYTE> black(size), rgba(size);
								std::memset(bits,0,size);
								const bool first=!!DrawIconEx(dc,0,0,handle,w,h,frame,nullptr,DI_NORMAL);
								GdiFlush();std::memcpy(black.data(),bits,size);
								std::memset(bits,255,size);
								const bool second=!!DrawIconEx(dc,0,0,handle,w,h,frame,nullptr,DI_NORMAL);
								GdiFlush();
								if (first && second)
								{
									const auto white=static_cast<const BYTE*>(bits);
									for(size_t p=0;p<size;p+=4)
									{
										const int delta=std::clamp((int(white[p])-black[p]+int(white[p+1])-black[p+1]
											+int(white[p+2])-black[p+2])/3,0,255);
										const int a=255-delta;
										rgba[p+3]=BYTE(a);
										for(int c=0;c<3;++c)
											rgba[p+c]=a?BYTE(std::clamp(int(black[p+2-c])*255/a,0,255)):0;
									}
									ok=Quantize(rgba.data(),w*4,w,h,out);
									if(ok && !icon) {out.HotX=info.xHotspot;out.HotY=info.yHotspot;}
								}
								SelectObject(dc,old);
							}
						}
						if(dib) DeleteObject(dib);
						if(dc) DeleteDC(dc);
					}
				}
				if(info.hbmColor) DeleteObject(info.hbmColor);
				if(info.hbmMask) DeleteObject(info.hbmMask);
			}
			if(icon) DestroyIcon(handle); else DestroyCursor(reinterpret_cast<HCURSOR>(handle));
			return ok;
		}

		bool Resize(Indexed& image,int scale)
		{
			if(scale==100) return true;
			const int w=(std::max)(1,image.W*scale/100),h=(std::max)(1,image.H*scale/100);
			if(!Dimensions(w,h)) return false;
			std::vector<BYTE> result(size_t(w)*h);
			for(int y=0;y<h;++y) for(int x=0;x<w;++x)
				result[size_t(y)*w+x]=image.Pixels[size_t(y*image.H/h)*image.W+x*image.W/w];
			if(image.HotX>=0) image.HotX=image.HotX*w/image.W;
			if(image.HotY>=0) image.HotY=image.HotY*h/image.H;
			image.W=w;image.H=h;image.Pixels=std::move(result);
			return true;
		}

		Point2D Hotspot(const Definition& d,const Indexed& image)
		{
			Point2D result {image.HotX>=0?image.HotX:image.W/2,image.HotY>=0?image.HotY:image.H/2};
			const auto comma=d.Hotspot.find(',');
			if(comma!=std::string::npos)
			{
				auto parse=[](std::string s,int size,int fallback)
				{
					const auto first=s.find_first_not_of(" \t");
					if(first==std::string::npos) return fallback;
					s=s.substr(first,s.find_last_not_of(" \t")-first+1);
					s=Lower(s);
					if(s=="left"||s=="top") return 0;
					if(s=="center"||s=="middle") return size/2;
					if(s=="right"||s=="bottom") return size-1;
					char* end=nullptr;const auto n=std::strtol(s.c_str(),&end,10);
					return end && !*end ? static_cast<int>(std::clamp(n,0L,long(size-1))) : fallback;
				};
				result.X=parse(d.Hotspot.substr(0,comma),image.W,result.X);
				result.Y=parse(d.Hotspot.substr(comma+1),image.H,result.Y);
			}
			return result;
		}

		Definition::Frame BuildFrame(const Definition& d,int frame)
		{
			Indexed image;
			const auto dot=d.Image.find_last_of('.');
			const auto ext=dot==std::string::npos?std::string{}:Lower(d.Image.substr(dot));
			bool ok=false;
			if (!_stricmp(d.Image.c_str(),"none"))
			{
				image.W=image.H=1;image.Pixels={0};ok=true;
			}
			else if(ext==".shp"||ext==".sha") ok=ReadShape(d,frame,image);
			else if(ext==".cur"||ext==".ani"||ext==".ico") ok=ReadWindows(d,frame,image);
			else ok=ReadRaster(d,frame,image);
			if(!ok || !Resize(image,d.Scale))
			{
				Debug::Log("[Cursors] %s: cannot decode frame %d of %s; using native fallback\n",
					d.Name.c_str(),frame,d.Image.c_str());
				return {};
			}
			// One fully padded, uncompressed frame. The native background saver
			// and cursor blitter therefore see exactly the replacement bounds.
			auto bytes=std::make_unique<BYTE[]>(32+image.Pixels.size());
			std::memset(bytes.get(),0,32);
			W16(bytes.get()+2,image.W);W16(bytes.get()+4,image.H);W16(bytes.get()+6,1);
			W16(bytes.get()+12,image.W);W16(bytes.get()+14,image.H);
			W16(bytes.get()+16,1);W16(bytes.get()+18,static_cast<unsigned>(image.Pixels.size()));
			W32(bytes.get()+28,32);
			std::memcpy(bytes.get()+32,image.Pixels.data(),image.Pixels.size());
			auto shape=reinterpret_cast<SHPStruct*>(bytes.get());
			Published.push_back(std::move(bytes));
			return {shape,Hotspot(d,image)};
		}

		int Start(const Definition& d,int nativeStart)
		{
			return d.Start>=0?d.Start:(!_stricmp(d.Image.c_str(),"mouse.sha")?nativeStart:0);
		}

		int Count(const Definition& d,int nativeCount)
		{
			return d.Count>0?d.Count:(!_stricmp(d.Image.c_str(),"mouse.sha")
				?std::clamp(nativeCount,1,MaxFrames):1);
		}

		void __fastcall Draw(WWMouseClass* self,void*,const Point2D& hot,const SHPStruct* shape,int frame)
		{
			if(frame>=Sentinel && frame<Sentinel+NativeCount*SlotStride)
			{
				const int slot=(frame-Sentinel)/SlotStride, code=(frame-Sentinel)%SlotStride;
				const bool mini=code>=MaxFrames;
				const int offset=code%MaxFrames;
				const auto& old=Original[slot];
				const int oldStart=mini&&old.MiniFrame>=0?old.MiniFrame:old.Frame;
				const int oldCount=mini&&old.MiniFrame>=0?old.MiniCount:old.Count;
				auto d=mini?MiniBound[slot]:Bound[slot];
				if(d)
				{
				int source=Start(*d,oldStart)+offset;
				if(!d->SequenceFrames.empty())
				{
					const unsigned now=GetTickCount();
					const Point2D point {self->GetX(),self->GetY()};
					const bool moved=HaveMouse && (point.X!=LastMouse.X || point.Y!=LastMouse.Y);
					if(moved)
					{
						const double angle=std::atan2(double(point.X-LastMouse.X),double(LastMouse.Y-point.Y));
						MouseFacing=(static_cast<int>(std::lround(angle*4.0/3.141592653589793))+8)%8;
						LastMotion=now;
					}
					HaveMouse=true;LastMouse=point;
					const bool focus=GetForegroundWindow()==self->hWnd;
					const int identity=2*slot+(mini?1:0);
					if(LastSlot!=identity) {d->Playback={};LastSlot=identity;}
					const int state=FrameSequences::Interaction(d->Playback,d->SequenceFrames,MouseFacing,true,
						focus && (GetAsyncKeyState(VK_LBUTTON)&0x8000),
						focus && (GetAsyncKeyState(VK_RBUTTON)&0x8000),
						moved || now-LastMotion<80,now,true);
					if(state>=0)
					{
						const auto fields=FrameSequences::Get(d->SequenceFrames,state,MouseFacing);
						const int selected=FrameSequences::LocalFrame(fields,now-d->Playback.Started,
							FrameSequences::Transient(state));
						if(selected>=0) source=selected;
					}
					else source=Start(*d,oldStart)+(offset%Count(*d,oldCount));
				}
					auto found=d->Frames.find(source);
					if(found==d->Frames.end()) found=d->Frames.emplace(source,BuildFrame(*d,source)).first;
					if(found->second.Shape)
					{
						OriginalDraw(self,found->second.Hot,found->second.Shape,0);
						return;
					}
				}
				// Never pass our synthetic frame indices into the native SHP.
				frame=oldStart+offset%(std::max)(1,oldCount);
			}
			OriginalDraw(self,hot,shape,frame);
		}

		bool Install()
		{
			if(!WWMouseClass::Instance) return false;
			auto vtable=*reinterpret_cast<DWORD**>(WWMouseClass::Instance);
			auto slot=&vtable[1]; // deleting destructor, then WWMouseClass::Set_Cursor
			const auto replacement=reinterpret_cast<DWORD>(&Draw);
			if(*slot==replacement) return OriginalDraw!=nullptr;
			OriginalDraw=reinterpret_cast<DrawFn>(*slot);
			if(!OriginalDraw) return false;
			DWORD protect=0;
			if(!VirtualProtect(slot,sizeof(*slot),PAGE_EXECUTE_READWRITE,&protect)) return false;
			*slot=replacement;
			DWORD ignored=0;VirtualProtect(slot,sizeof(*slot),protect,&ignored);
			return true;
		}
	}

	void Load(CCINIClass* ini)
	{
		// Presentation definitions are global rules, not scenario simulation state.
		if(ini!=CCINIClass::INI_Rules) return;
		const int entries=ini->GetKeyCount("Cursors");
		if(!entries && !CapturedNative) return;
		if(!Install())
		{
			Debug::Log("[Cursors] Native mouse unavailable; custom cursors not activated\n");
			return;
		}
		if(!CapturedNative)
		{
			for(int i=0;i<NativeCount;++i) Original[i]=MouseCursor::Cursors[i];
			CapturedNative=true;
		}
		for(int i=0;i<NativeCount;++i) MouseCursor::Cursors[i]=Original[i];
		Bound.fill(nullptr);MiniBound.fill(nullptr);Registry.clear();

		for(int i=0;i<entries;++i)
		{
			const auto key=ini->GetKeyName("Cursors",i);
			if(!key) continue;
			const auto name=Read(ini,"Cursors",key);
			if(name.empty()) continue;
			Definition d;
			d.Name=name;
			const auto section=name.c_str();
			d.Native=NativeIndex(Read(ini,section,"Native"));
			d.Image=Read(ini,section,"Image");
			const auto resource=Read(ini,section,"Image/Resource");
			if(!resource.empty()) d.Image=resource;
			if(d.Image.empty()) d.Image="mouse.sha";
			d.Mini=Read(ini,section,"MinimapCursor");
			d.Hotspot=Read(ini,section,"Hotspot");
			d.Start=ini->ReadInteger(section,"StartFrame",-1);
			d.Count=ini->ReadInteger(section,"FrameCount",-1);
			d.Rate=ini->ReadInteger(section,"FrameRate",-1);
			auto scale=Read(ini,section,"Scale");
			if(!scale.empty()) d.Scale=std::clamp(std::atoi(scale.c_str()),1,400);
			auto cell=Read(ini,section,"CellSize");
			if(!cell.empty() && (sscanf_s(cell.c_str(),"%d,%d",&d.CellW,&d.CellH)!=2 ||
				!Dimensions(d.CellW,d.CellH))) d.CellW=d.CellH=0;
			if(d.Start < -1 || d.Start>32767 || d.Count < -1 || d.Count==0 || d.Count>MaxFrames ||
				d.Rate < -1 || d.Rate>32767)
			{
				Debug::Log("[Cursors] Invalid frame range or cadence for %s\n",section);
				continue;
			}
			FrameSequences::Specs specs {};
			FrameSequences::ReadLayer(specs,[&](const std::string& key){return Read(ini,section,key.c_str());},
				[&](const std::string& key,const std::string& value)
				{Debug::INIParseFailed(section,key.c_str(),value.c_str(),"Invalid Frames attribute");});
			if(std::any_of(specs.begin(),specs.end(),[](const auto& s){return s.Present;}))
			{
				d.SequenceFrames=FrameSequences::Empty();
				const auto original=d.Native>=0?Original[d.Native]:MouseCursor {};
				const int start=Start(d,original.Frame),count=Count(d,original.Count);
				for(int i=0;i<FrameSequences::StateCount;++i)
					if(specs[i].Present && !FrameSequences::Resolve(d.SequenceFrames,i,specs[i],
						start,count,1,d.Rate>=0?d.Rate:4))
						Debug::Log("[Frames][%s] Rejected sequence %s\n",section,FrameSequences::Names[i]);
			}
			auto id=Lower(name);
			auto entry=Registry.insert_or_assign(id,std::move(d));
			// A named definition may be unbound and used as a minimap cursor.
			if(entry.first->second.Native>=0) Bound[entry.first->second.Native]=&entry.first->second;
		}
		for(int i=0;i<NativeCount;++i)
		{
			auto d=Bound[i];
			if(!d) continue;
			auto& native=MouseCursor::Cursors[i];
			const auto& old=Original[i];
			native.Frame=Sentinel+i*SlotStride;
			native.Count=Count(*d,old.Count);
			native.Interval=d->Rate>=0?d->Rate:(native.Count>1?(std::max)(1,old.Interval):0);
			if(!d->SequenceFrames.empty()) native.Interval=1; // poll local input even for a static Ready frame
			if(!d->Mini.empty())
			{
				const auto mini=Registry.find(Lower(d->Mini));
				if(mini!=Registry.end())
				{
					MiniBound[i]=&mini->second;
					native.MiniFrame=native.Frame+MaxFrames;
					native.MiniCount=Count(mini->second,old.MiniCount);
					if(!mini->second.SequenceFrames.empty()) native.Interval=1;
				}
				else Debug::Log("[Cursors] Unknown MinimapCursor %s for %s\n",d->Mini.c_str(),d->Name.c_str());
			}
		}
	}
}


// Only replace the native Shape_Number call within InfantryClass::Draw_It.
// Do not replace the simulation's other callers or change missions/commands.
namespace
{
	constexpr DWORD InfantryDrawBegin=0x518F90, InfantryDrawEnd=InfantryDrawBegin+1689;
	constexpr DWORD NativeShapeNumber=0x518D80;
	using ShapeNumberFn=int(__thiscall*)(const InfantryClass*);
	using ResolvePointFn=bool(__thiscall*)(ScrollClass*,const Point2D&,CellStruct&,CoordStruct&,ObjectClass*&,bool&,bool&);
	int __fastcall InfantryPresentationFrame(InfantryClass* self,void*)
	{
		const int fallback=reinterpret_cast<ShapeNumberFn>(NativeShapeNumber)(self);
		if(!self || !self->Type) return fallback;
		// Preserve disguise graphics and selection concealment.
		if(!self->IsClearlyVisibleTo(HouseClass::CurrentPlayer)) return fallback;
		auto ext=InfantryExt::TryFetch(self);
		auto type=InfantryTypeExt::TryFetch(self->Type);
		if(!ext || !type || type->FrameDefinitions.empty()) return fallback;
		auto image=self->GetImage();
		if(!image || image->Frames<=0) return fallback;
		const int direction=static_cast<int>(self->PrimaryFacing.Current().GetFacing<8>());
		int state=static_cast<int>(self->SequenceAnim);
		if(state<0) state=0;
		auto& pb=ext->FramePlayback;
		const unsigned now=GetTickCount();
		auto mouse=WWMouseClass::Instance;
		bool hover=false,left=false,right=false;
		if(mouse && mouse->IsCaptured() && GetForegroundWindow()==mouse->hWnd && TacticalClass::Instance)
		{
			const auto& bounds=*reinterpret_cast<const RectangleStruct*>(0xB0CE28);
			Point2D point {mouse->GetX()-bounds.X,mouse->GetY()-bounds.Y};
			if(point.X>=0 && point.Y>=0 && point.X<bounds.Width && point.Y<bounds.Height)
			{
				CellStruct cell {};CoordStruct coord {};ObjectClass* object=nullptr;bool fog=false,shadow=false;
				if(reinterpret_cast<ResolvePointFn>(0x692300)(&MouseClass::Instance,point,cell,coord,object,fog,shadow))
					hover=!fog&&!shadow&&object==self;
			}
			left=(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0;
			right=(GetAsyncKeyState(VK_RBUTTON)&0x8000)!=0;
		}
		const auto& data=type->FrameDefinitions;
		const int interaction=FrameSequences::Interaction(pb,data,direction,hover,left,right,false,now);
		// Input reactions are strictly visual. Do not obscure active firing,
		// death, deployment or other simulation-critical animations.
		const bool safe=state==0 || state==1 || state==2 || state==3 ||
			state==6 || state==9 || state==10 || state==16 || state==17 || state==23 || state==24;
		int frame=-1;
		if(safe && interaction>=0)
			frame=FrameSequences::LocalFrame(FrameSequences::Get(data,interaction,direction),now-pb.Started,
				FrameSequences::Transient(interaction));
		if(frame<0 && FrameSequences::Playable(data,state,direction))
		{
			const auto f=FrameSequences::Get(data,state,direction);
			const unsigned tick=static_cast<unsigned>(Unsorted::CurrentFrame);
			if(pb.NativeState!=state || self->Animation.Value==0)
			{
				if(pb.NativeState!=state) pb.NativeStarted=tick;
				pb.NativeState=state;
			}
			const unsigned phase=f.Rate<0?static_cast<unsigned>((std::max)(0,self->Animation.Value)):
				f.Rate==0?0:(tick-pb.NativeStarted)/static_cast<unsigned>(f.Rate);
			frame=f.Start+static_cast<int>(phase%static_cast<unsigned>(f.Count));
		}
		return frame>=0 && frame<image->Frames?frame:fallback;
	}
	DWORD RelativeCallTarget(DWORD at)
	{
		auto b=reinterpret_cast<const BYTE*>(at);
		if(*b!=0xE8) return 0;
		DWORD rel=0;std::memcpy(&rel,b+1,4);return at+5+rel;
	}
}
void InstallInfantryFramePresentation()
{
	static bool attempted=false;
	if(attempted) return;
	attempted=true;
	DWORD match=0;
	for(DWORD at=InfantryDrawBegin;at+5<=InfantryDrawEnd;++at)
		if(RelativeCallTarget(at)==NativeShapeNumber)
		{
			if(match) {Debug::Log("[Frames] Multiple native infantry drawing call sites; not patched.\n");return;}
			match=at;
		}
	if(!match) {Debug::Log("[Frames] Native infantry drawing call not found; presentation unavailable.\n");return;}
	Patch::Apply_CALL(match,reinterpret_cast<DWORD>(&InfantryPresentationFrame));
	Debug::Log("[Frames] Infantry presentation call redirected at %08X\n",match);
}
