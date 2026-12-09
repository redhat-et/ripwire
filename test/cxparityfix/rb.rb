def sw(x)
  r = 0
  case x
  when 1 then r = 10
  when 2 then r = 20
  when 3 then r = 30
  else r = 0
  end
  r
end

def bo(a, b, c)
  if a && b || c
    return 1
  end
  0
end

def te(a)
  a ? 1 : 2
end

def nl(xs, ys)
  n = 0
  for i in xs
    for j in ys
      if i == j
        n += 1
      end
    end
  end
  n
end

def t2(f, g)
  begin
    f.call
  rescue ArgumentError
    g.call
  rescue StandardError
    g.call
  end
end

def tc(f, g)
  begin
    f.call
  rescue StandardError
    g.call
  end
end
