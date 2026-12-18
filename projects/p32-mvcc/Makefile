# p32-mvcc。make test → clippy・cargo test、make observe → 観測、make validate → スターターでテストが失敗することの確認。
# p30-kv_log の crc32 を使う（../p30-kv_log が要る）。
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
	@sed -i 's|path = "../p30-kv_log"|path = "../../../p30-kv_log"|' target/validate/Cargo.toml
	@cp tests/reference/starter/db.rs target/validate/src/db.rs
	@if (cd target/validate && CARGO_TARGET_DIR=../validate-build tests/run_tests.sh > ../v.log 2>&1); then echo "validate: NG（スターターでテストが通った）"; exit 1; \
	 else echo "validate: スターターではテストが失敗する: OK"; fi

clean:
	cargo clean
