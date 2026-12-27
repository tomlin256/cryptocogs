# Crypto.com (Exchange v1): `include/exchange/cryptocom/` and `src/cryptocom/`

Namespace `exchange::cryptocom` (`::rest::`, `::ws::`), behind `CRYPTOCOGS_BUILD_CRYPTOCOM`. Links `exchange_common`, `exchange_http` and OpenSSL (PUBLIC: `auth.hpp` declares signing helpers), and no other venue. Read the comment at the top of a header (`auth.hpp`, `rest_api.hpp`, `ws*.hpp`) before editing it: wire formats, signing and quirks are there.

- Orders are placed over REST. The WS is an `ExchangeWsClient` behind a `HeartbeatResponder` (`ws.hpp`).
- Not covered: advanced orders, bots, staking, fiat and margin.
