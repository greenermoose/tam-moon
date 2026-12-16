-- Compare runtimes on the benchmarks: median of RUNS runs each.
-- Usage: run.lua <runtime> ...   The first is compared with the others.
local RUNS = tonumber(os.getenv("RUNS") or "") or 5
local dir = arg[0]:match("^(.*)/") or "."
local names, seen, times = {}, {}, {}

local results = {}
for r, runtime in ipairs(arg) do
  times[r] = {}
  for trial = 1, RUNS do
    local p = assert(io.popen(("%s %s/bench.lua"):format(runtime, dir)))
    local count = 0
    for line in p:lines() do
      local name, sec, value = line:match("^(%S+) (%S+) (.+)$")
      assert(name and tonumber(sec), "bad benchmark output: " .. line)
      count = count + 1
      if r == 1 and trial == 1 then
        results[name] = value
      end
      assert(results[name] == value, runtime .. " differs on " .. name)
      if not times[r][name] then
        times[r][name] = {}
        if not seen[name] then
          names[#names + 1] = name
          seen[name] = true
        end
      end
      table.insert(times[r][name], tonumber(sec))
    end
    assert(count > 0 and count == #names, "missing benchmark result")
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
local logs, counts = {}, {}
for _, name in ipairs(names) do
  local m = {}
  io.write(("%-12s"):format(name))
  for r = 1, #arg do
    if times[r][name] then
      m[r] = median(times[r][name])
      io.write(("%12.3f"):format(m[r]))
    else
      io.write((" "):rep(11), "—")
    end
  end
  for r = 2, #arg do
    if m[1] and m[r] then
      local ratio = m[r] / m[1]
      io.write(("%11.2fx"):format(ratio))
      logs[r] = (logs[r] or 0) + math.log(ratio)
      counts[r] = (counts[r] or 0) + 1
    else
      io.write((" "):rep(11), "—")
    end
  end
  io.write("\n")
end
io.write(("%-12s"):format("mean"), (" "):rep(12 * #arg))
for r = 2, #arg do
  if counts[r] then
    io.write(("%11.2fx"):format(math.exp(logs[r] / counts[r])))
  else
    io.write((" "):rep(11), "—")
  end
end
io.write("\n\nAbove 1.00x, tam-moon is faster. The mean is geometric.\n")
