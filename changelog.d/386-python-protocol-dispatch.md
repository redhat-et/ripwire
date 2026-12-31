### Added — a Python call on a `Protocol`-typed receiver reaches every class that satisfies the Protocol (#386, thanks @thebrownhuman)

`def render( d: Drawable ): d.draw()` listed only `Drawable.draw`, the Protocol's `...` stub. It now lists the `draw` of every
in-tree class that has all of the Protocol's methods too, whether the class names the Protocol as a base or not. A class counts
when each method, its own or one from its in-tree bases, takes every call the Protocol's method takes and is awaited or iterated
the same way; parameter and result types are not compared. Read from the source: `typing.Protocol` and
`typing_extensions.Protocol` under any import spelling, a Protocol built on other in-tree Protocols, `async def` and async
generators, `@abstractmethod`. The receiver's annotation counts when it is a plain name its file defines or imports. The answer stays as
before for a Protocol that has an attribute, a property, `__call__` or a decorated member, for one with a base outside the tree,
and for one with a single method, which half a tree satisfies by accident. Gate: `test/pyprotocolcheck.sh`.
