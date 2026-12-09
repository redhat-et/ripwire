package k

// the imported package's one file holds only its package clause (the fixture is parsed, never built)
import "example.com/m/pkg/onlydoc"

func K() int { return 1 }
