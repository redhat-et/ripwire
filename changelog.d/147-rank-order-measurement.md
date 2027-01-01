### Documented — how far down the PageRank order is provably right, measured on ten repositories (#147, thanks @thebrownhuman)

`bench/rankcertify/` holds the report, the patch that dumps the ranks with their last residual, and the script that reads the dump. The
bound of the stopping rule proves the first 3 to 28 rows of the order; a bound per row proves 9 to 116, and on nine of the ten
repositories what ends it is an exact tie. No output changes.
