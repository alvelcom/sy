.PHONY: sy
sy:
	@make -C cmd/sy build
	@mv cmd/sy/sy sy

.PHONY: test
test:
	@make -C cmd/sy test-all

.PHONY: clean
clean:
	@make -sC cmd/sy clean-all
