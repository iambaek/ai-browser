// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_PAGE_SESSION_H_
#define CHROME_BROWSER_AGENT_BROWSER_PAGE_SESSION_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/types/expected.h"
#include "base/values.h"

namespace content {
class WebContents;
}

namespace agent_browser {

using EvalCallback =
    base::OnceCallback<void(base::expected<base::Value, std::string>)>;

// Attaches to `contents` with an in-process DevTools client, runs one
// Runtime.evaluate (awaitPromise, returnByValue), and detaches.
// The expression runs in the page. It does not synthesize OS input.
// `contents` must belong to the Agent Space window.
void EvaluateInPage(content::WebContents* contents,
                    const std::string& expression,
                    EvalCallback callback);

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_PAGE_SESSION_H_
