-- Compare runtimes on the benchmarks: median of RUNS runs each.
-- Usage: run.lua <runtime> ...   The first is compared with the others.
local RUNS = tonumber(os.getenv("RUNS") or "") or 5
local dir = arg[0]:match("^(.*)/") or "."
local names, times = {}, {}

for r, runtime in ipairs(arg) do
  times[r] = {}
  for _ = 1, RUNS do
    local p = assert(io.popen(("%s %s/bench.lua"):format(runtime, dir)))
    for line in p:lines() do
      local name, sec = line:match("^(%S+) (%S+)")
      if not times[r][name] then
        times[r][name] = {}
        if r == 1 then names[#names + 1] = name end
      end
      table.insert(times[r][name], tonumber(sec))
    end
    if not p:close() then io.stderr:write(runtime, " failed\n") os.exit(1) end
  end
end

local function median(t)
  table.sort(t)
  return t[(#t + 1) // 2]
end

io.write(("%-12s"):format("seconds"))
for _, runtime in ipairs(arg) do
  io.write(("%12s"):format(runtime:match("[^/]+$")))
end
for r = 2, #arg do io.write(("%12s"):format("vs " .. arg[r]:match("[^/]+$"))) end
io.write("\n")
local logs = {}
for _, name in ipairs(names) do
  local m = {}
  io.write(("%-12s"):format(name))
  for r = 1, #arg do
    m[r] = median(times[r][name])
    io.write(("%12.3f"):format(m[r]))
  end
  for r = 2, #arg do
    io.write(("%11.2fx"):format(m[r] / m[1]))
    logs[r] = (logs[r] or 0) + math.log(m[r] / m[1])
  end
  io.write("\n")
end
io.write(("%-12s"):format("mean"), (" "):rep(12 * #arg))
for r = 2, #arg do io.write(("%11.2fx"):format(math.exp(logs[r] / #names))) end
io.write("\n\nAbove 1.00x, tam-moon is faster. The mean is geometric.\n")
