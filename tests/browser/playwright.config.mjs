// Browser tests for the WebAssembly build. Runs against dist/ served over HTTP by serve.mjs, or against a
// deployment when TPT_BASE_URL is set (e.g. a Vercel preview URL).
import { defineConfig, devices } from '@playwright/test';

const baseURL = process.env.TPT_BASE_URL || 'http://127.0.0.1:8765/';
const local = !process.env.TPT_BASE_URL;
process.env.TPT_RUN_STARTED ||= String(Date.now()); // the workers inherit it (writeArtifact)
const reports = process.env.TPT_REPORT_DIR || '../../artifacts/playwright';

export default defineConfig({
	testDir: '.',
	testMatch: /.*\.spec\.mjs/,
	timeout: 120_000,
	expect: { timeout: 15_000 },
	// Tests that measure how fast something runs are marked @quiet: `npm test` runs them on their own, afterwards.
	fullyParallel: true,
	workers: process.env.TPT_WORKERS ? Number(process.env.TPT_WORKERS) : '100%',
	retries: 0,
	outputDir: `${reports}/output`,
	reporter: [
		['list'],
		['json', { outputFile: `${reports}/results.json` }],
		['html', { outputFolder: `${reports}/report`, open: 'never' }],
	],
	use: {
		baseURL,
		// Vercel deployments behind Deployment Protection: "Protection Bypass for Automation" secret
		extraHTTPHeaders: process.env.VERCEL_AUTOMATION_BYPASS_SECRET ? {
			'x-vercel-protection-bypass': process.env.VERCEL_AUTOMATION_BYPASS_SECRET,
			'x-vercel-set-bypass-cookie': 'true',
		} : undefined,
		viewport: { width: 1280, height: 800 },
		acceptDownloads: true,
		// The site's service worker (sw.js) caches files and can answer requests itself; tests see the network
		// directly unless they opt in (app.spec.mjs tests the service worker).
		serviceWorkers: 'block',
		trace: 'off', // recording every test costs a lot of time; to look into a failure, run it with --trace on
		screenshot: 'only-on-failure',
	},
	projects: [
		// Target is Microsoft Edge (Chromium). Set TPT_BROWSER_CHANNEL=msedge where Edge is installed.
		{ name: 'chromium', use: { ...devices['Desktop Chrome'], channel: process.env.TPT_BROWSER_CHANNEL || undefined, viewport: { width: 1280, height: 800 } } },
	],
	webServer: local ? {
		command: 'node serve.mjs ../../dist 8765',
		url: baseURL,
		reuseExistingServer: false,
		timeout: 30_000,
	} : undefined,
});
