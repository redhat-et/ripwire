package main

import (
	"example.com/ext"
	"example.com/org/modb/pkg/client"
)

func main() { client.Dial(); ext.Ext() }
