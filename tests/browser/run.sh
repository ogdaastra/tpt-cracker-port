#!/usr/bin/env bash
# The whole suite: first everything that can run side by side, then the @quiet tests, which measure speed, on their
# own. Arguments go to Playwright (e.g. --shard=1/2).
cd "$(dirname "$0")"
npx playwright test --grep-invert @quiet "$@"
parallel=$?
TPT_REPORT_DIR="${TPT_REPORT_DIR:-../../artifacts/playwright}-quiet" \
	npx playwright test --grep @quiet --workers 1 --pass-with-no-tests "$@"
quiet=$?
exit $((parallel || quiet))
