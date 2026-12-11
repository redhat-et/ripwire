.class public abstract Lcom/example/R;
.super Ljava/lang/Object;

# an abstract method: its signature goes straight to .end method, so it has no body.

.method public abstract run()V
.end method

# abstract with an annotation block after the signature: metadata, not a statement, so it stays bodyless too.

.method public abstract tagged()V
    .annotation runtime Ljava/lang/Deprecated;
    .end annotation
.end method

# abstract with a comment before .end method: a comment is no statement, so it stays bodyless (CR #1030).

.method public abstract noted()V
    # implemented by subclasses
.end method

# a comment before the first statement: still a body, which starts at that comment as before.

.method public lead()V
    # say nothing
    return-void
.end method
