#pragma once
#include <array>
#include <charconv>
#include <string>
#include <string_view>
#include <vector>
#include <limits>
#include <algorithm>

// Shared graphical states. Native infantry indices 0..41 are unchanged.
namespace FrameSequences
{
	inline constexpr const char* Names[] = {
		"Ready","Guard","Prone","Walk","FireUp","Down","Crawl","Up","FireProne",
		"Idle1","Idle2","Die1","Die2","Die3","Die4","Die5","Tread","Swim",
		"WetIdle1","WetIdle2","WetDie1","WetDie2","WetAttack","Hover","Fly","Tumble",
		"FireFly","Deploy","Deployed","DeployedFire","DeployedIdle","Undeploy","Cheer",
		"Paradrop","AirDeathStart","AirDeathFalling","AirDeathFinish","Panic","Shovel",
		"Carry","SecondaryFire","SecondaryProne","Move",
		"LeftPress","LeftHold","LeftRelease","RightPress","RightHold","RightRelease",
		"MouseEnter","MouseLeave","MouseOver"
	};
	inline constexpr int NativeCount = 42, Move = 42, LeftPress = 43, LeftHold = 44,
		LeftRelease = 45, RightPress = 46, RightHold = 47, RightRelease = 48,
		MouseEnter = 49, MouseLeave = 50, MouseOver = 51;
	inline constexpr int StateCount = sizeof(Names)/sizeof(*Names);
	inline constexpr const char* Directions[] = {"N","NE","E","SE","S","SW","W","NW"};
	inline constexpr int SlotSize = 25; // facings; 8 x (start,count,rate)
	struct Fields { int Start=-1, Count=-1, Rate=-1; };
	struct Spec
	{
		Fields General;
		int Facings=-1;
		std::array<Fields,8> Direction {};
		bool Present=false;
	};
	using Specs = std::array<Spec,StateCount>;
	using Data = std::vector<int>;
	inline bool Number(std::string_view s,int& out)
	{
		while(!s.empty() && (s.front()==' ' || s.front()=='\t')) s.remove_prefix(1);
		while(!s.empty() && (s.back()==' ' || s.back()=='\t')) s.remove_suffix(1);
		int n=0;
		const auto r=std::from_chars(s.data(),s.data()+s.size(),n);
		if(r.ec!=std::errc{} || r.ptr!=s.data()+s.size() || n<0 || n>32767) return false;
		out=n; return true;
	}
	template<class Read,class Invalid>
	void ReadLayer(Specs& specs,Read read,Invalid invalid)
	{
		for(int i=0;i<StateCount;++i)
		{
			auto& s=specs[i];
			const std::string base=std::string("Frames/")+Names[i]+"/";
			auto field=[&](const std::string& key,int& dst,bool facings=false)
			{
				const auto value=read(key);
				if(value.empty()) return;
				int n=0;
				if(!Number(value,n) || (facings && n!=1 && n!=2 && n!=4 && n!=8))
				{ invalid(key,value); return; }
				dst=n;s.Present=true;
			};
			field(base+"Start",s.General.Start);
			field(base+"Count",s.General.Count);
			field(base+"Facings",s.Facings,true);
			field(base+"Rate",s.General.Rate);
			for(int j=0;j<8;++j)
			{
				const auto key=base+"Facing/"+Directions[j]+"/";
				field(key+"Start",s.Direction[j].Start);
				field(key+"Count",s.Direction[j].Count);
				field(key+"Rate",s.Direction[j].Rate);
			}
		}
	}
	inline Data Empty() { return Data(StateCount*SlotSize,0); }
	// Direction-specific starts are anchors. Missing positions are extrapolated
	// from the preceding two defined anchors (normalized by index separation);
	// with only one anchor, the general Count is the increment.
	inline bool Resolve(Data& data,int state,const Spec& s,int start,int count,int facings,int rate)
	{
		if(!s.Present) return false;
		if(s.General.Start>=0) start=s.General.Start;
		if(s.General.Count>=0) count=s.General.Count;
		if(s.General.Rate>=0) rate=s.General.Rate;
		if(s.Facings>0) facings=s.Facings;
		else for(const auto& d:s.Direction) if(d.Start>=0 || d.Count>=0 || d.Rate>=0) {facings=8;break;}
		if(facings!=1 && facings!=2 && facings!=4 && facings!=8) return false;
		if(start<0 || count<0) return false;
		std::array<int,SlotSize> row {};
		row[0]=facings;
		int prev=-1,last=0,prevStart=0,lastStart=start;
		for(int i=0;i<facings;++i)
		{
			const auto& d=s.Direction[i*(8/facings)];
			long long at=lastStart;
			if(d.Start>=0)
			{
				at=d.Start;
				if(i!=last) {prev=last;prevStart=lastStart;last=i;}
				lastStart=d.Start;
			}
			else if(i>last)
			{
				at=prev<0?lastStart+1LL*(i-last)*count:
					lastStart+1LL*(lastStart-prevStart)*(i-last)/(last-prev);
			}
			const int n=d.Count>=0?d.Count:count;
			const int r=d.Rate>=0?d.Rate:rate;
			if(at<0 || at>32767 || n>32767 || (n && at+n-1>32767)) return false;
			row[1+3*i]=static_cast<int>(at);row[2+3*i]=n;row[3+3*i]=r;
		}
		if(data.size()!=StateCount*SlotSize) data=Empty();
		std::copy(row.begin(),row.end(),data.begin()+state*SlotSize);
		return true;
	}
	inline bool Defined(const Data& d,int state)
	{ return state>=0 && state<StateCount && d.size()==StateCount*SlotSize && d[state*SlotSize]>0; }
	inline Fields Get(const Data& d,int state,int direction)
	{
		if(!Defined(d,state)) return {};
		const int p=state*SlotSize,f=d[p], i=((direction*f+4)/8)%f;
		return {d[p+1+3*i],d[p+2+3*i],d[p+3+3*i]};
	}
	inline bool Playable(const Data& d,int state,int direction)
	{ return Get(d,state,direction).Count>0; }
	inline bool Transient(int state)
	{ return state==LeftPress || state==LeftRelease || state==RightPress ||
		state==RightRelease || state==MouseEnter || state==MouseLeave; }
	inline bool MovingState(int state)
	{ return state==3 || state==6 || state==17 || state==23 || state==24; }
	// Local presentation state only; never serialized into the simulation.
	struct Playback
	{
		int State=-1, Facing=0, NativeState=-1;
		unsigned Started=0, NativeStarted=0;
		bool Initialized=false, Hover=false, Left=false, Right=false;
	};
	inline int Interaction(Playback& p,const Data& d,int direction,bool hover,bool left,bool right,
		bool moving,unsigned now,bool cursor=false)
	{
		const auto can=[&](int s){return Playable(d,s,direction);};
		int event=-1;
		if(p.Initialized)
		{
			if(hover && left!=p.Left) event=left?LeftPress:LeftRelease;
			else if(hover && right!=p.Right) event=right?RightPress:RightRelease;
			else if(hover!=p.Hover) event=hover?MouseEnter:MouseLeave;
		}
		p.Initialized=true;p.Hover=hover;p.Left=left;p.Right=right;
		int next=-1;
		if(event>=0 && can(event)) next=event;
		else if(Transient(p.State) && can(p.State))
		{
			auto f=Get(d,p.State,direction);
			const unsigned rate=static_cast<unsigned>((std::max)(1,f.Rate<0?4:f.Rate))*16;
			if(now-p.Started<rate*static_cast<unsigned>(f.Count)) next=p.State;
		}
		if(next<0)
		{
			if(hover && left && can(LeftHold)) next=LeftHold;
			else if(hover && right && can(RightHold)) next=RightHold;
			else if(hover && can(MouseOver)) next=MouseOver;
			else if(cursor && moving && can(Move)) next=Move;
			else if(cursor && can(0)) next=0;
		}
		if(next!=p.State || (event>=0 && next==event)) {p.State=next;p.Started=now;}
		return next;
	}
	inline int LocalFrame(Fields f,unsigned elapsed,bool transient=false)
	{
		if(f.Count<=0) return -1;
		const unsigned rate=static_cast<unsigned>((std::max)(1,f.Rate<0?4:f.Rate))*16;
		const unsigned n=f.Rate==0?0:elapsed/rate;
		return f.Start+static_cast<int>(transient?(std::min)(n,static_cast<unsigned>(f.Count-1)):n%f.Count);
	}
}
