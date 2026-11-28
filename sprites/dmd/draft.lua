-- Draft a 4-level dot-matrix picture from a concept crop (majority-free mean
-- downsample + contrast stretch). Returns the sprite and prints the grid.
return function(src, X0, Y0, X1, Y1, H)
  local s = app.open(src)
  local img = Image(s.cels[1].image)
  local W = math.floor(H * (X1 - X0) / (Y1 - Y0) + 0.5)
  local lums = {}
  for y = 0, H - 1 do for x = 0, W - 1 do
    local sum, n = 0, 0
    for sy = Y0 + math.floor(y * (Y1 - Y0) / H), Y0 + math.floor((y + 1) * (Y1 - Y0) / H) - 1 do
      for sx = X0 + math.floor(x * (X1 - X0) / W), X0 + math.floor((x + 1) * (X1 - X0) / W) - 1 do
        local c = Color(img:getPixel(sx, sy)); sum = sum + 0.3 * c.red + 0.59 * c.green + 0.11 * c.blue; n = n + 1
      end
    end
    lums[#lums + 1] = sum / n
  end end
  local sorted = {} for i, v in ipairs(lums) do sorted[i] = v end table.sort(sorted)
  local lo, hi = sorted[math.floor(#sorted * 0.1) + 1], sorted[math.floor(#sorted * 0.97)]
  s:close()
  local out = Sprite(W, H, ColorMode.RGB)
  local dst = out.cels[1].image
  local key = { [0] = '.', 'd', 'm', 'w' }
  local cols = { d = Color{r=89,g=89,b=89}, m = Color{r=166,g=166,b=166}, w = Color{r=255,g=255,b=255} }
  local rows = {}
  for y = 0, H - 1 do
    local r = ''
    for x = 0, W - 1 do
      local t = (lums[y * W + x + 1] - lo) / math.max(1, hi - lo)
      local lv = t < 0.25 and 0 or t < 0.5 and 1 or t < 0.78 and 2 or 3
      local ch = key[lv]; r = r .. ch
      if ch ~= '.' then dst:drawPixel(x, y, cols[ch]) end
    end
    rows[#rows + 1] = r
  end
  print(W .. 'x' .. H) print(table.concat(rows, '\n'))
  return out
end
