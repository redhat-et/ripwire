package srv

import "example.com/m/pkg/pb"

// server embeds pb's Unimplemented struct: mustEmbedUnimplementedGreeterServer is promoted from pb, so server is a GreeterServer.
type server struct {
	pb.UnimplementedGreeterServer
}

func (server) Greet() string { return "hi" }

func Serve(g pb.GreeterServer) string {
	return g.Greet()
}
