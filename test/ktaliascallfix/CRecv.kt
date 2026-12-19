package crecv

import a.build as make

fun recvRun(t: Any) = t.make()

fun safeRecvRun(t: Any?) = t?.make()
