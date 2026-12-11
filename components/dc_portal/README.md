# dc_portal

`dc_portal` is the common Dragon-family management plane. It starts the ESP-IDF
HTTP server, serves the `dc_ui` SPA in both station and AP modes, runs captive DNS,
and exposes JSON endpoints for Wi-Fi scans and credentials, fallback-AP settings,
event logs, OTA, and factory reset.

Products supply identity, their API route table, and optional callbacks:

- `describe_product` returns a schema containing sections and fields for settings
  that are not common to every Dragon device.
- `apply_product` validates and persists submitted product settings. Existing NVS
  namespaces and keys remain the product/component's responsibility.
- `authorize` gates mutations. Wi-Fi provisioning remains open only while the
  device is in captive-portal mode so an unconfigured device is recoverable.
- `guard_operation` keeps product safety policy in force before OTA or reset.
- `validate_image` restricts which ESP-IDF project identities may be selected
  for the next boot after an otherwise valid OTA upload.
- `factory_reset` clears product settings before core clears Wi-Fi credentials.
- `serve_page` serves the page of the product at `/`, `/setup` and each GET that no other route takes, which includes the captive portal. Without it, core serves the `dc_ui` page. A product with its own page can serve the `dc_ui` page at a different route with `dc_ui_spa_asset()`. `dc_ui` is optional: if the build has no `dc_ui`, core does not link it. Then a GET without `serve_page` gets a 404.
- `run_route` runs the handler of each built-in route, with the registered pattern. A product can measure these requests with the code of its own routes, for example a request duration metric by route and status code.
- `httpd_config` and `register_product_routes` preserve product server tuning and
  allow an existing API implementation to register routes without owning the
  server lifecycle.

The provisioning contract is versioned separately at
`GET /api/v1/provisioning`. Product API v2 state and command semantics are not
interpreted by core; the supplied route table continues to own them.

A handler that sends a response before it reads all of the request body must
return `ESP_FAIL`. Then httpd closes the socket. If the handler returns `ESP_OK`,
httpd reads and discards the rest of the body. That read has no time limit, and
`Content-Length` has no limit. Thus a slow client can stop the server. The
built-in routes do this automatically. Routes from `product_routes` and
`register_product_routes` must do it themselves.
