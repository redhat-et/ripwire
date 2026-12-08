package c

import (
	"fmt"
	_ "example.com/m/pkg/b"
	"example.com/m/pkg/d"
	"example.com/m/pkg/iface"
	ext "k8s.io/api/core/v1"
)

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

type Wrapper struct {
	d.Unique
}

func UseUnique(w *Wrapper) int {
	fmt.Println(ext.Pod{})
	return w.Do()
}
