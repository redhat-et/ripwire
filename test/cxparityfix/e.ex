defmodule P do
  def sw(x) do
    case x do
      1 -> 10
      2 -> 20
      3 -> 30
      _ -> 0
    end
  end

  def swc(x) do
    cond do
      x == 1 -> 10
      x == 2 -> 20
      x == 3 -> 30
      true -> 0
    end
  end

  def bo(a, b, c) do
    if a && b || c do
      1
    end
  end

  def t2(f, g) do
    try do
      f.()
    rescue
      e in ArgumentError -> g.(e)
      e in RuntimeError -> g.(e)
    end
  end

  def tc(f, g) do
    try do
      f.()
    rescue
      e in RuntimeError -> g.(e)
    end
  end

  def la(xs) do
    Enum.map(xs, fn x -> x + 1 end)
  end
end
