-- @description Video effects: Prompt LiveGrade or Bloodshot
local r = reaper
local title = "Video effects prompt"
local folder = assert(debug.getinfo(1,"S").source:match("^@(.*/)"))

--- Encode user input as a single inert argument, including quotes and separators.
local function hex(byte)
  return ("%02x"):format(byte:byte())
end

--- Validate all controls before applying changes in one undo step.
local function live(lines)
  assert(r.CountSelectedTracks(0)==1, "Select one video track for LiveGrade.")
  local track = r.GetSelectedTrack(0,0)
  local fx = r.TrackFX_AddByName(track,"LiveGrade",false,0)
  local changes = {}
  for i=3,#lines do
    local id, op, n = lines[i]:match("^(%d+) (%a+) ([%d%.%-]+)$")
    id,n = tonumber(id),tonumber(n)
    assert(id and n and (id<=4 or (id>=18 and id<=25)), "Invalid control")
    if op=="check" or op=="add" then
      assert(fx>=0, "Add a live effect before refining it.")
    end
    if fx>=0 then
      local env = r.GetFXEnvelope(track,fx,id,false)
      assert(not env, "This parameter has an envelope. Edit the envelope or remove it first.")
    end
    if op=="check" then
      assert(math.abs(r.TrackFX_GetParamNormalized(track,fx,id)-n)<.001,
        "That effect is not active on the first LiveGrade instance.")
    else
      if op=="add" then
        n = math.max(0,math.min(1,r.TrackFX_GetParamNormalized(track,fx,id)+n))
      end
      assert((op=="set" or op=="add") and n>=0 and n<=1,"Invalid parameter value")
      changes[#changes+1] = {id,n}
    end
  end
  assert(#changes>0, "No live settings supplied")
  r.Undo_BeginBlock()
  --- Keep auto-insertion and slider changes together so Undo restores the previous look.
  local function apply()
    if fx<0 then fx=r.TrackFX_AddByName(track,"LiveGrade",false,1) end
    assert(fx>=0, "Install LiveGrade 1.3 and rescan CLAP plugins.")
    local _,label = r.TrackFX_GetParamName(track,fx,25)
    assert(label=="Overlay speed", "LiveGrade 1.3 required.")
    for _,change in ipairs(changes) do
      assert(r.TrackFX_SetParamNormalized(track,fx,change[1],change[2]),"Control update failed")
    end
    r.TrackFX_Show(track,fx,3)
    r.UpdateArrange()
  end
  local ok,err = pcall(apply)
  r.Undo_EndBlock("Video prompt: "..lines[2],-1)
  if not ok then error(err) end
end

--- Show the validated recipe and destination before changing the project.
local function run()
  local ok,text = r.GetUserInputs(title,1,"Prompt:,extrawidth=340","vhs 40 + embers 70 + warm 30")
  if not ok then return end
  assert(#text>0 and #text<=500,"Enter 1 to 500 bytes.")
  assert(not folder:find('"'),"Unsupported script path")
  local cmd = '/usr/bin/python3 "'..folder..'video_prompt.py" '..text:gsub(".",hex)
  local result = r.ExecProcess(cmd,0)
  local lines = {}
  for line in result:gmatch("[^\r\n]+") do lines[#lines+1]=line end
  assert(table.remove(lines,1)=="0",table.concat(lines,"\n"))
  assert(lines[1]=="live" or lines[1]=="render","Invalid prompt result")
  local target = lines[1]=="live" and "LiveGrade on the selected track" or
    "Bloodshot: render selected item as a new take (REAPER waits during rendering)"
  if r.MB(target.."\n\n"..lines[2].."\n\nApply?",title,1)~=1 then return end
  if lines[1]=="live" then live(lines)
  else assert(loadfile(folder.."Bloodshot.lua"))(lines[3]) end
end

local ok,err = pcall(run)
if not ok then r.MB(tostring(err),title,0) end
