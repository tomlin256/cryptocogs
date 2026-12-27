# Kraken: `include/exchange/kraken/` and `src/kraken/`

Namespace `exchange::kraken` (`::rest::`, `::ws::`), the only Kraken surface, behind `CRYPTOCOGS_BUILD_KRAKEN`. Links `exchange_common`, `exchange_http` and OpenSSL (PUBLIC: `auth.hpp` declares signing helpers), and no other venue. Read the comment at the top of a header (`auth.hpp`, `rest_api.hpp`, `ws*.hpp`) before editing it: wire formats, signing and quirks are there.

- Two frame classifiers: `kraken_frame_descriptor` binds `ExchangeWsClient`; `identify_message` / `MessageKind` serves callers of raw frames.
- A new endpoint, WS method or channel copies an existing one (`rest_api.hpp`, `ws_api.hpp`) and is tested in the matching `test_*` file. A new WS message needs a `MessageKind` value handled in both `identify_message()` and `kraken_frame_descriptor()` (which needs the `correlation_id` / `route_key`).
