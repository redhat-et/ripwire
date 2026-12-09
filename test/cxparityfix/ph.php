<?php
function sw($x) {
  $r = 0;
  switch ($x) {
    case 1: $r = 10; break;
    case 2: $r = 20; break;
    case 3: $r = 30; break;
    default: $r = 0;
  }
  return $r;
}

function bo($a, $b, $c) {
  if ($a && $b || $c) { return 1; }
  return 0;
}

function te($a) {
  return $a ? 1 : 2;
}

function nl($xs, $ys) {
  $n = 0;
  foreach ($xs as $i) {
    foreach ($ys as $j) {
      if ($i == $j) { $n += 1; }
    }
  }
  return $n;
}

function t2($f, $g) {
  try { $f(); } catch (TypeError $e) { $g(); } catch (Exception $e) { $g(); }
}

function nc($a, $b) {
  return $a ?? $b;
}

function tc($f, $g) {
  try { $f(); } catch (Exception $e) { $g(); }
}
