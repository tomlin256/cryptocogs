# Binance: `include/exchange/binance/` and `src/binance/`

Namespace `exchange::binance` (`::rest::`, `::ws::`), behind `CRYPTOCOGS_BUILD_BINANCE`. Links `exchange_common`, `exchange_http` and OpenSSL (PUBLIC: `auth.hpp` declares signing helpers), and no other venue. Read the comment at the top of a header (`auth.hpp`, `rest_api.hpp`, `ws*.hpp`) before editing it: wire formats, signing and quirks are there.

- Two WS protocols, streams and the trading API, each an `ExchangeWsClient` alias.
- Captured messages: `docs/plans/appendix-binance-message-formats.md`.
