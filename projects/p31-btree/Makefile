# p31-btree。make → ライブラリ、make test → clippy・cargo test、make observe → 観測、
# make validate → スターターでテストが失敗することの確認。
.PHONY: all test observe validate clean
all:
	cargo build --release

test:
	tests/run_tests.sh

observe:
	examples/run_observe.sh

validate:
	@rm -rf target/validate && mkdir -p target/validate
	@cp -r Cargo.toml src tests examples target/validate/
	@cp tests/reference/starter/btree.rs target/validate/src/btree.rs
	@if (cd target/validate && CARGO_TARGET_DIR=../validate-build tests/run_tests.sh > ../v.log 2>&1); then echo "validate: NG（スターターでテストが通った）"; exit 1; \
	 else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	cargo clean
