# p13-packet_parser。make → target/release/packet_parser、make test → clippy・cargo test・tcpdump との比べ合わせ、
# make validate → スターターでテストが失敗することの確認。
.PHONY: all test validate clean
all:
	cargo build --release

test:
	tests/run_tests.sh

# スターター（tcp.rs の中身がない）に差し替えた写しで、テストが失敗することを確かめる
validate:
	@rm -rf target/validate && mkdir -p target/validate
	@cp -r Cargo.toml src tests target/validate/
	@cp tests/reference/starter/tcp.rs target/validate/src/tcp.rs
	@if (cd target/validate && CARGO_TARGET_DIR=../validate-build tests/run_tests.sh > ../v.log 2>&1); then echo "validate: NG（スターターでテストが通った）"; exit 1; \
	 else echo "validate: スターターではテストが失敗する: OK（$$(grep -c FAIL target/v.log) 項目）"; fi

clean:
	cargo clean
