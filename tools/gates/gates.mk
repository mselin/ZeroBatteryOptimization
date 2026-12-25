# include tools/gates/gates.mk
# Then add `gates` to check-fast and `gates-all` to check-full.
.PHONY: gates gates-all gates-report
gates:
	@tools/gates/run fast
gates-all:
	@tools/gates/run all
gates-report:
	@tools/gates/run report
