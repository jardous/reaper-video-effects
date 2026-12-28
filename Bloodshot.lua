-- @description Bloodshot: Render video effect as new take
local r = reaper
local title = "Bloodshot video effects"
local worker = debug.getinfo(1,"S").source:match("^@(.*/)") .. "render_take.py"
local recipe = ...

--- Quote one argument for REAPER's direct process launcher.
local function quote(value)
  assert(not value:find('["\r\n]'), "Unsupported quote or newline in a path")
  return '"' .. value .. '"'
end

--- Render one ordinary video take before touching the selected item.
local function run()
  assert(r.CountSelectedMediaItems(0) == 1, "Select exactly one video item.")
  local item = r.GetSelectedMediaItem(0, 0)
  local take = assert(r.GetActiveTake(item), "The item needs an active take.")
  local source = r.GetMediaItemTake_Source(take)
  assert(r.GetMediaSourceType(source) == "VIDEO", "Select an MP4 video take.")
  local path = r.GetMediaSourceFileName(source)
  assert(path:lower():match("%.mp4$"), "Use a constant frame rate MP4.")
  assert(r.GetMediaItemTakeInfo_Value(take, "D_PLAYRATE") == 1 and
    r.GetTakeNumStretchMarkers(take) == 0, "Use a normal-speed take without stretch markers.")
  assert(r.GetMediaItemInfo_Value(item, "B_ALLTAKESPLAY") == 0, "Disable Play all takes first.")
  if not recipe then
    local ok, fields = r.GetUserInputs(title, 2,
      "warm / cool / lift / contrast / blur / grain,Strength (1 to 100),extrawidth=140", "warm,60")
    if not ok then return end
    local name, amount = fields:lower():match("^%s*(%a+)%s*,%s*(%d+)%s*$")
    assert(name, "Invalid effect or strength.")
    recipe = name.." "..amount
  end
  local args, labels = {}, {}
  for name, amount in recipe:gmatch("([a-z]+) (%d+)") do
    assert((" warm cool lift contrast blur grain "):find(" "..name.." ",1,true)
      and tonumber(amount) >= 1 and tonumber(amount) <= 100, "Invalid effect or strength.")
    args[#args+1] = name.." "..amount
    labels[#labels+1] = name.." "..amount.."%"
  end
  assert(#args > 0 and table.concat(args," ") == recipe, "Invalid render recipe")
  local preset = recipe:match("^%a+")
  local dest = r.GetProjectPath("") .. "/Bloodshot-" .. preset .. "-" .. r.genGuid(""):gsub("[{}]", "") .. ".mp4"
  local offset = r.GetMediaItemTakeInfo_Value(take, "D_STARTOFFS")
  local duration = r.GetMediaItemInfo_Value(item, "D_LENGTH")
  local cmd = table.concat({"/usr/bin/python3", quote(worker), quote(path), quote(dest),
    tostring(offset), tostring(duration), recipe}, " ")
  local result = r.ExecProcess(cmd, 0)
  assert(result:match("^0\n") and r.file_exists(dest), "Render failed:\n" .. result:sub(-1500))
  local media = assert(r.PCM_Source_CreateFromFile(dest), "REAPER cannot open " .. dest)
  r.Undo_BeginBlock()
  local added = r.AddTakeToMediaItem(item)
  if not added or not r.SetMediaItemTake_Source(added, media) then
    r.PCM_Source_Destroy(media)
    r.Undo_EndBlock(title, -1)
    if added then r.Undo_DoUndo2(0) end
    error("Could not attach the rendered take.")
  end
  r.GetSetMediaItemTakeInfo_String(added, "P_NAME", "Bloodshot: "..table.concat(labels," + "), true)
  r.SetActiveTake(added)
  r.UpdateItemInProject(item)
  r.Undo_EndBlock(title, -1)
end

local ok, message = pcall(run)
if not ok then r.MB(tostring(message), title, 0) end
