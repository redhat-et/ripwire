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
