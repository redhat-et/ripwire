function bo(a, b, c)
  if a and b or c then
    return 1
  end
  return 0
end

function nl(xs, ys)
  local n = 0
  for _, i in ipairs(xs) do
    for _, j in ipairs(ys) do
      if i == j then
        n = n + 1
      end
    end
  end
  return n
end
