-- Run with reaper-smoke.sh in an isolated config and virtual X server.
local D=assert(os.getenv("ATLAS_DIR"))
local f=assert(io.open(D.."/report.log","w"))
local function out(...)
 f:write(table.concat({...},"\t").."\n"); f:flush()
end
assert(reaper.GetResourcePath()==D.."/config/REAPER")
out("REAPER",reaper.GetAppVersion(),reaper.GetResourcePath())
local names={}
for i=0,20000 do
 local ok,name,path=reaper.EnumInstalledFX(i)
 if not ok then break end
 local num=name:match("^VST3i?: Atlas (%d%d%d) ")
 if num then
   local n=tonumber(num)
   assert(not names[n],name.." duplicated")
   assert(path:find(D.."/.vst3/",1,true)==1,path)
   names[n]=name
   out("SCAN",n,name,path)
 end
end
for n=1,150 do assert(names[n],"missing class "..n) end
local first=tonumber(os.getenv("ATLAS_START") or "1")
local last=tonumber(os.getenv("ATLAS_END") or "150")
local i=first
local track,start,parameter,miditrack
local function pump(action)
 reaper.defer(function()
  local ok,err=xpcall(action,debug.traceback)
  if not ok then out("FAIL",i,err);f:close() end
 end)
end
local nextfx
local function check()
 local elapsed=reaper.time_precise()-start
 local ack=io.open(D.."/"..i..".painted","r")
 if ack then ack:close() end
 if elapsed<0.220 or (not ack and elapsed<4) then pump(check);return end
 assert(ack,"missing painted child window")
 assert(reaper.TrackFX_GetFloatingWindow(track,0),"editor missing")
 assert(reaper.GetPlayState()==1,"playback not active")
 local a,b=reaper.Track_GetPeakInfo(track,0),reaper.Track_GetPeakInfo(track,1)
 if (a<=1e-9 or b<=1e-9) and elapsed<0.60 then pump(check);return end
 assert(a==a and b==b and a<math.huge and b<math.huge,"nonfinite output")
 assert(a>1e-9 and b>1e-9,"missing stereo signal")
 reaper.OnStopButton()
 reaper.TrackFX_Show(track,0,2)
 assert(reaper.TrackFX_Delete(track,0))
 if miditrack then reaper.DeleteTrack(miditrack);miditrack=nil end
 reaper.DeleteTrack(track)
 out("PASS",i,names[i],parameter,a,b)
 i=i+1
 if i>last then out("DONE",last-first+1); f:close();return end
 pump(nextfx)
end
function nextfx()
 local name=names[i]
 reaper.InsertTrackAtIndex(0,false)
 track=assert(reaper.GetTrack(0,0))
 local fx=reaper.TrackFX_AddByName(track,name,false,-1)
 assert(fx==0,"failed to instantiate "..name)
 local ok,s=reaper.TrackFX_GetFXName(track,fx,"")
 assert(ok and s==name,s)
 assert(reaper.TrackFX_GetNumParams(track,fx)>=13)
 assert(reaper.TrackFX_SetParamNormalized(track,fx,4,0.397))
 local ok,chunk=reaper.GetTrackStateChunk(track,"",false)
 assert(ok and #chunk>100)
 assert(reaper.TrackFX_Delete(track,fx))
 assert(reaper.TrackFX_GetCount(track)==0)
 assert(reaper.SetTrackStateChunk(track,chunk,false))
 assert(reaper.TrackFX_GetCount(track)==1)
 assert(not reaper.TrackFX_GetOffline(track,fx))
 assert(reaper.TrackFX_GetEnabled(track,fx))
 parameter=reaper.TrackFX_GetParamNormalized(track,fx,4)
 assert(math.abs(parameter-0.397)<1e-5,"state did not restore")
 -- 096 is a MIDI-gated effect and requires both a note and audio.
 if i==96 then
  reaper.InsertTrackAtIndex(1,false)
  miditrack=assert(reaper.GetTrack(0,1))
  local send=reaper.CreateTrackSend(miditrack,track)
  assert(send>=0)
  assert(reaper.SetTrackSendInfo_Value(miditrack,0,send,"I_SRCCHAN",-1))
  local item=assert(reaper.CreateNewMIDIItemInProj(miditrack,0,1.2,false))
  local take=assert(reaper.GetActiveTake(item))
  assert(reaper.MIDI_InsertNote(take,false,false,12,1100,0,60,108,false))
 end
 if name:find("^VST3i:") then
  local item=assert(reaper.CreateNewMIDIItemInProj(track,0,1.2,false))
  local take=assert(reaper.GetActiveTake(item))
  assert(reaper.MIDI_InsertNote(take,false,false,12,1100,0,60,108,false))
 else
  local item=assert(reaper.AddMediaItemToTrack(track))
  local take=assert(reaper.AddTakeToMediaItem(item))
  local src=assert(reaper.PCM_Source_CreateFromFile(D.."/input.wav"))
  assert(reaper.SetMediaItemTake_Source(take,src))
  assert(reaper.SetMediaItemInfo_Value(item,"D_LENGTH",1.2))
 end
 reaper.TrackFX_Show(track,fx,3)
 reaper.SetEditCurPos(0,false,false)
 reaper.OnPlayButton()
 start=reaper.time_precise()
 pump(check)
end
pump(nextfx)
