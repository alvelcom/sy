.PHONY: sy
sy:
	@$(MAKE) -C cmd/sy build
	@mv cmd/sy/sy sy

.PHONY: test
test:
	@$(MAKE) -C cmd/sy test-all

.PHONY: clean
clean:
	@$(MAKE) -sC cmd/sy clean-all
