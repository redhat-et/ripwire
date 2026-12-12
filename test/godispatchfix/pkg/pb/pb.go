package pb

// The gRPC shape: the generated server interface holds an unexported method its own package's Unimplemented struct provides.
type GreeterServer interface {
	Greet() string
	mustEmbedUnimplementedGreeterServer()
}

type UnimplementedGreeterServer struct{}

func (UnimplementedGreeterServer) Greet() string                         { return "" }
func (UnimplementedGreeterServer) mustEmbedUnimplementedGreeterServer() {}
