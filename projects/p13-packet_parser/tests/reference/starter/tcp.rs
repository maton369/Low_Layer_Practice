// p13-packet_parser のスターター: TCP（src/tcp.rs をこの形から書く）。
// make validate は、この版でテストが失敗することを確かめる。
//
// 書く順番の目安（HINTS.md）:
//   1. ポート・印・seq・ack・窓を読み、"Flags [S], seq 100, win 1000, length 0" の形にする
//   2. オプション（mss・sackOK・TS・nop・wscale）
//   3. 会話ごとの相対の番号（Conversations）
//   4. 記録が切れたときの " [|tcp]" と " [|tcp]>"（tests/pcaps/trunc.pcap）

use std::fmt::Write as _;

use crate::bytes::{Buf, Trunc};
use crate::ip::Addrs;
use crate::print::Ctx;

#[derive(Default)]
pub struct Conversations {}

pub fn print(ctx: &mut Ctx, _conv: &mut Conversations, buf: Buf<'_>, _length: u32, addrs: Addrs) -> Result<(), Trunc> {
    ctx.proto = "tcp";
    let (sport, dport) = (buf.u16(0)?, buf.u16(2)?);
    let _ = write!(ctx.out, "{}.{sport} > {}.{dport}: TODO", addrs.src(), addrs.dst());
    Ok(())
}
