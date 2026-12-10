package c

import "example.com/m/pkg/iface"

type WeightedScorer struct {
	iface.Scorer
	w int
}

func Run(ws *WeightedScorer) int {
	return ws.Score()
}

func Run2(s iface.Scorer) int {
	return s.Score()
}
