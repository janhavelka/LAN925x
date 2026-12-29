# Prompt 87 — Implement the optional profiles and equipment procedures

Status: PARTIAL
Revision: a6a92af7e82bfaf889228c932911d122ba455c46
Output: campaign-options
Checks: NOT RUN

## Evidence

The checkout already contains [optional profiles and comparisons](../../tools/campaign_options.py),
[firmware generation](../../tools/campaign_firmware.py), the [example dispatcher](../../examples/esp_idf_bringup/main/OptionCampaign.h)
and [host tests](../../tests/test_campaign_options.py). The offline audit
covered selected wake and direct SPI cases. The full [acceptance tests](../prompts/87_campaign-options.md#acceptance-tests)
remain outstanding.

Resume by comparing the existing paths with cases 75–85. Record each
variant's commands, operator steps, negative tests and pinned firmware
builds before advancing to rehearsal. Hosted CI remains deferred.
The full firmware matrix and campaign rehearsal have yet to run.
No physical result is recorded.
