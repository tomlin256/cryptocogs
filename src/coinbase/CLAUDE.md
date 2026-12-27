# Coinbase (Exchange API, ex-Coinbase Pro): `include/exchange/coinbase/` and `src/coinbase/`

Namespace `exchange::coinbase` (`::rest::`, `::ws::`), behind `CRYPTOCOGS_BUILD_COINBASE`. Links `exchange_common`, `exchange_http` and OpenSSL (PUBLIC: `auth.hpp` declares signing helpers), and no other venue. Read the comment at the top of a header (`auth.hpp`, `rest_api.hpp`, `ws*.hpp`) before editing it: wire formats, signing and quirks are there.

- Orders are placed over REST only; FIX is deferred (plan coinbase-fix-order-entry).
- `CoinbaseStreamClient` is bespoke pub/sub, not an `ExchangeWsClient` (why: `ws_streams.hpp`).
