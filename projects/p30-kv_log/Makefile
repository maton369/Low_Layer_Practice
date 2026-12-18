# p30-kv_log。make → target/release/kvlog、make test → clippy・cargo test・kill -9 のテスト、
# make validate → スターターでテストが失敗することの確認。
.PHONY: all test validate clean
all:
	cargo build --release

test:
	tests/run_tests.sh

validate:
	@rm -rf target/validate && mkdir -p target/validate
	@cp -r Cargo.toml src tests target/validate/
	@cp tests/reference/starter/record.rs target/validate/src/record.rs
	@if (cd target/validate && CARGO_TARGET_DIR=../validate-build tests/run_tests.sh > ../v.log 2>&1); then echo "validate: NG（スターターでテストが通った）"; exit 1; \
	 else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	cargo clean
