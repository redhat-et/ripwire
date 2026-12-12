package deepc

import (
	"example.com/m/pkg/deepa"
	"example.com/m/pkg/deepb"
)

// Outer embeds deepa.Mid: o.Ping() is deepa.Deep.Ping (Mid -> Base -> Deep), never deepb.Base.Ping
type Outer struct {
	deepa.Mid
}

func UseDeepPing(o *Outer) int {
	return o.Ping()
}

// o.Hello() is deepa.Base.Hello (depth 2 through the one-package Mid), never deepb.Base.Hello
func UseDeepHello(o *Outer) int {
	return o.Hello()
}

// o.Spin() is deepa.Core.Spin (depth 2, every name one package's): the control proven before and after
func UseDeepSpin(o *Outer) int {
	return o.Spin()
}

// Outer2 embeds deepa.Hub, whose name deepb shares: o.Pong() is deepa.Wheel.Pong (Hub -> Spoke -> Wheel), never deepb.Leaf.Pong
type Outer2 struct {
	deepa.Hub
}

func UseHubPong(o *Outer2) int {
	return o.Pong()
}

var _ = deepb.Other{}
