// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "base/compiler_specific.h"
#include "base/memory/raw_ptr.h"
#include "chrome/browser/agent_browser/agent_browser_importer.h"

#include <stdint.h>

#include <algorithm>
#include <array>
#include <climits>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/base_paths.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/path_service.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/agent_browser/agent_browser_crypto_mac.h"
#include "chrome/browser/agent_browser/agent_browser_import_extras.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/password_manager/factories/profile_password_store_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/password_manager/core/browser/password_form.h"
#include "components/password_manager/core/browser/password_store/password_store_interface.h"
#include "components/password_manager/core/browser/password_store/stored_credential.h"
#include "components/password_manager/core/browser/password_string.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "net/cookies/canonical_cookie.h"
#include "net/cookies/cookie_access_result.h"
#include "net/cookies/cookie_constants.h"
#include "net/cookies/cookie_inclusion_status.h"
#include "net/cookies/cookie_options.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"
#include "third_party/boringssl/src/include/openssl/crypto.h"
#include "third_party/boringssl/src/include/openssl/evp.h"
#include "third_party/boringssl/src/include/openssl/sha.h"
#include "third_party/sqlite/sqlite3.h"
#include "url/gurl.h"

namespace agent_browser {
namespace {

constexpr int kMaxHistory = 5000;
constexpr int kMaxPasswords = 5000;
constexpr int kMaxCookies = 10000;
constexpr int64_t kMaxBookmarkBytes = 20 * 1024 * 1024;

struct BookmarkItem {
  std::string name;
  std::string url;
  std::vector<BookmarkItem> children;
};

struct HistoryItem {
  std::string url;
  std::string title;
  int64_t last_visit = 0;
};

struct PasswordItem {
  std::string origin_url;
  std::string signon_realm;
  std::string username;
  std::string password;
  int64_t date_created = 0;
};

struct CookieItem {
  std::string host;
  std::string name;
  std::string value;
  std::string path;
  int64_t creation = 0;
  int64_t expires = 0;
  int64_t last_access = 0;
  bool secure = false;
  bool httponly = false;
  int same_site = -1;
};

struct Payload {
  std::string error;
  std::string profile_name;
  base::ListValue warnings;
  std::vector<BookmarkItem> bookmark_roots;
  std::vector<HistoryItem> history;
  std::vector<PasswordItem> passwords;
  std::vector<CookieItem> cookies;
  ChromeExtras extras;
};

base::FilePath ChromeRoot() {
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return base::FilePath();
  }
  return home.Append("Library").Append("Application Support").Append("Google").Append("Chrome");
}

bool ProfileNameOk(const std::string& name) {
  return !name.empty() && name.find('/') == std::string::npos &&
         name.find('\\') == std::string::npos &&
         name.find("..") == std::string::npos;
}

std::string ReadLastUsedProfile(const base::FilePath& root) {
  std::string json;
  if (!base::ReadFileToString(root.Append("Local State"), &json)) {
    return "Default";
  }
  std::optional<base::Value> parsed = base::JSONReader::Read(json, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_dict()) {
    return "Default";
  }
  const base::DictValue* profile = parsed->GetDict().FindDict("profile");
  if (!profile) {
    return "Default";
  }
  const std::string* last = profile->FindString("last_used");
  if (!last || !ProfileNameOk(*last)) {
    return "Default";
  }
  return *last;
}

// Chrome on macOS encrypts cookies and passwords as
// "v10" || AES-128-CBC(PKCS7), key = PBKDF2-HMAC-SHA1(secret, "saltysalt",
// 1003, 16), IV = 16 spaces. tests/chrome_crypto.test.js locks this.
// Vector: secret "peanuts", plaintext "cookie-value" ->
// 76313091ad93c1f656dbad529c869b2c9beead
bool DecryptChromeV10(std::string_view secret,
                      base::span<const uint8_t> blob,
                      std::string* out) {
  if (blob.size() < 19 || blob[0] != 'v' || blob[1] != '1' || blob[2] != '0') {
    return false;
  }
  base::span<const uint8_t> cipher = blob.subspan(size_t{3});
  if (cipher.size() > static_cast<size_t>(INT_MAX)) {
    return false;
  }
  std::array<uint8_t, 16> key{};
  static constexpr auto kSalt =
      std::to_array<uint8_t>({'s', 'a', 'l', 't', 'y', 's', 'a', 'l', 't'});
  if (PKCS5_PBKDF2_HMAC(secret.data(), secret.size(), kSalt.data(), kSalt.size(),
                        1003, EVP_sha1(), key.size(), key.data()) != 1) {
    return false;
  }
  std::array<uint8_t, 16> iv;
  iv.fill(static_cast<uint8_t>(' '));
  bssl::UniquePtr<EVP_CIPHER_CTX> ctx(EVP_CIPHER_CTX_new());
  if (!ctx || EVP_DecryptInit_ex(ctx.get(), EVP_aes_128_cbc(), nullptr,
                                 key.data(), iv.data()) != 1) {
    OPENSSL_cleanse(key.data(), key.size());
    return false;
  }
  std::vector<uint8_t> plain(cipher.size() + 16);
  base::span<uint8_t> plain_bytes = base::as_writable_byte_span(plain);
  int out_len = 0;
  int final_len = 0;
  const int update_ok =
      EVP_DecryptUpdate(ctx.get(), plain_bytes.data(), &out_len, cipher.data(),
                        static_cast<int>(cipher.size()));
  if (update_ok != 1 || out_len < 0 ||
      static_cast<size_t>(out_len) > plain_bytes.size()) {
    OPENSSL_cleanse(key.data(), key.size());
    return false;
  }
  const int final_ok = EVP_DecryptFinal_ex(
      ctx.get(), plain_bytes.subspan(static_cast<size_t>(out_len)).data(),
      &final_len);
  OPENSSL_cleanse(key.data(), key.size());
  if (final_ok != 1 || final_len < 0) {
    return false;
  }
  const size_t total =
      static_cast<size_t>(out_len) + static_cast<size_t>(final_len);
  if (total > plain.size()) {
    return false;
  }
  *out = std::string(base::as_string_view(plain_bytes.first(total)));
  return true;
}

void MaybeStripHostHash(std::string_view host, std::string* plaintext) {
  constexpr size_t kSha256Length = SHA256_DIGEST_LENGTH;
  if (!plaintext || plaintext->size() <= kSha256Length) {
    return;
  }
  std::array<uint8_t, kSha256Length> digest{};
  SHA256(base::as_byte_span(host).data(), host.size(), digest.data());
  base::span<const uint8_t> prefix =
      base::as_byte_span(*plaintext).first(kSha256Length);
  if (std::ranges::equal(prefix, digest)) {
    plaintext->erase(0, kSha256Length);
  }
}

class Sqlite {
 public:
  explicit Sqlite(const base::FilePath& path) {
    const std::string native = path.value();
    sqlite3* opened = nullptr;
    const int sqlite_status = sqlite3_open_v2(
        native.c_str(), &opened, SQLITE_OPEN_READONLY, nullptr);
    db_ = opened;
    if (sqlite_status != SQLITE_OK) {
      error_ = db_ ? sqlite3_errmsg(db_) : "sqlite open failed";
      Close();
    }
  }
  ~Sqlite() { Close(); }
  Sqlite(const Sqlite&) = delete;
  Sqlite& operator=(const Sqlite&) = delete;

  bool ok() const { return db_ != nullptr; }
  const std::string& error() const { return error_; }
  sqlite3* get() const { return db_; }

 private:
  void Close() {
    if (!db_) {
      return;
    }
    // sqlite3_close frees the handle. Drop the raw_ptr first so PartitionAlloc
    // does not treat the release as a dangling pointer.
    sqlite3_close(db_.ExtractAsDangling());
  }
  raw_ptr<sqlite3> db_ = nullptr;
  std::string error_;
};

bool CopyDb(const base::FilePath& src, const base::FilePath& dest) {
  if (!base::CopyFile(src, dest)) {
    return false;
  }
  base::CopyFile(base::FilePath(src.value() + "-wal"),
                 base::FilePath(dest.value() + "-wal"));
  base::CopyFile(base::FilePath(src.value() + "-shm"),
                 base::FilePath(dest.value() + "-shm"));
  return true;
}

BookmarkItem ParseBookmark(const base::DictValue& node) {
  BookmarkItem item;
  if (const std::string* name = node.FindString("name")) {
    item.name = *name;
  }
  const std::string* type = node.FindString("type");
  if (type && *type == "url") {
    if (const std::string* url = node.FindString("url")) {
      item.url = *url;
    }
    return item;
  }
  if (const base::ListValue* children = node.FindList("children")) {
    for (const base::Value& child : *children) {
      if (child.is_dict()) {
        item.children.push_back(ParseBookmark(child.GetDict()));
      }
    }
  }
  return item;
}

void ReadBookmarks(const base::FilePath& dir, Payload* out) {
  base::FilePath path = dir.Append("Bookmarks");
  std::optional<int64_t> size = base::GetFileSize(path);
  if (!size) {
    out->warnings.Append("Chrome Bookmarks file was not found");
    return;
  }
  if (*size > kMaxBookmarkBytes) {
    out->warnings.Append("Chrome Bookmarks file is too large to import");
    return;
  }
  std::string json;
  if (!base::ReadFileToString(path, &json)) {
    out->warnings.Append("Could not read Chrome Bookmarks");
    return;
  }
  std::optional<base::Value> parsed = base::JSONReader::Read(json, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_dict()) {
    out->warnings.Append("Chrome Bookmarks JSON could not be parsed");
    return;
  }
  const base::DictValue* roots = parsed->GetDict().FindDict("roots");
  if (!roots) {
    out->warnings.Append("Chrome Bookmarks has no roots");
    return;
  }
  static constexpr struct {
    const char* name;
    const char* title;
  } kRoots[] = {
      {"bookmark_bar", "Bookmarks bar"},
      {"other", "Other bookmarks"},
      {"synced", "Mobile bookmarks"},
  };
  for (const auto& root_info : kRoots) {
    const base::DictValue* root = roots->FindDict(root_info.name);
    if (!root) {
      continue;
    }
    BookmarkItem folder = ParseBookmark(*root);
    folder.name = root_info.title;
    folder.url.clear();
    out->bookmark_roots.push_back(std::move(folder));
  }
}

void ReadHistory(const base::FilePath& db_path, Payload* out) {
  Sqlite db(db_path);
  if (!db.ok()) {
    out->warnings.Append("Could not open Chrome History: " + db.error());
    return;
  }
  const char* sql =
      "SELECT url, title, last_visit_time FROM urls "
      "WHERE hidden = 0 ORDER BY last_visit_time DESC LIMIT ?";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.get(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    out->warnings.Append(std::string("History query failed: ") +
                         sqlite3_errmsg(db.get()));
    return;
  }
  sqlite3_bind_int(stmt, 1, kMaxHistory);
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    HistoryItem item;
    if (const unsigned char* url = sqlite3_column_text(stmt, 0)) {
      item.url = reinterpret_cast<const char*>(url);
    }
    if (sqlite3_column_type(stmt, 1) != SQLITE_NULL) {
      if (const unsigned char* title = sqlite3_column_text(stmt, 1)) {
        item.title = reinterpret_cast<const char*>(title);
      }
    }
    item.last_visit = sqlite3_column_int64(stmt, 2);
    out->history.push_back(std::move(item));
  }
  sqlite3_finalize(stmt);
}

void ReadPasswords(const base::FilePath& db_path,
                   std::string_view secret,
                   bool have_secret,
                   Payload* out) {
  Sqlite db(db_path);
  if (!db.ok()) {
    out->warnings.Append("Could not open Chrome Login Data: " + db.error());
    return;
  }
  const char* sql =
      "SELECT origin_url, signon_realm, username_value, password_value, "
      "date_created FROM logins LIMIT ?";
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db.get(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
    out->warnings.Append(std::string("Password query failed: ") +
                         sqlite3_errmsg(db.get()));
    return;
  }
  sqlite3_bind_int(stmt, 1, kMaxPasswords);
  int skipped = 0;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    const void* blob = sqlite3_column_blob(stmt, 3);
    const int blob_size = sqlite3_column_bytes(stmt, 3);
    if (!blob || blob_size <= 0) {
      continue;
    }
    if (!have_secret) {
      ++skipped;
      continue;
    }
    std::string password;
    // SAFETY: sqlite3_column_blob() returns blob_size bytes.
    base::span<const uint8_t> encrypted = UNSAFE_BUFFERS(base::span(
        reinterpret_cast<const uint8_t*>(blob), static_cast<size_t>(blob_size)));
    if (!DecryptChromeV10(secret, encrypted, &password) || password.empty()) {
      ++skipped;
      continue;
    }
    PasswordItem item;
    if (const unsigned char* origin = sqlite3_column_text(stmt, 0)) {
      item.origin_url = reinterpret_cast<const char*>(origin);
    }
    if (const unsigned char* realm = sqlite3_column_text(stmt, 1)) {
      item.signon_realm = reinterpret_cast<const char*>(realm);
    }
    if (sqlite3_column_type(stmt, 2) != SQLITE_NULL) {
      if (const unsigned char* user = sqlite3_column_text(stmt, 2)) {
        item.username = reinterpret_cast<const char*>(user);
      }
    }
    item.password = std::move(password);
    item.date_created = sqlite3_column_int64(stmt, 4);
    if (item.signon_realm.empty()) {
      item.signon_realm = item.origin_url;
    }
    out->passwords.push_back(std::move(item));
  }
  sqlite3_finalize(stmt);
  if (skipped > 0) {
    out->warnings.Append("Skipped " + base::NumberToString(skipped) +
                         " Chrome passwords that could not be decrypted");
  }
}

void ReadCookies(const base::FilePath& db_path,
                 std::string_view secret,
                 bool have_secret,
                 Payload* out) {
  Sqlite db(db_path);
  if (!db.ok()) {
    out->warnings.Append("Could not open Chrome Cookies: " + db.error());
    return;
  }
  const char* with_partition =
      "SELECT host_key, name, path, is_secure, is_httponly, creation_utc, "
      "expires_utc, last_access_utc, samesite, encrypted_value, value, "
      "top_frame_site_key FROM cookies LIMIT ?";
  const char* without_partition =
      "SELECT host_key, name, path, is_secure, is_httponly, creation_utc, "
      "expires_utc, last_access_utc, samesite, encrypted_value, value "
      "FROM cookies LIMIT ?";
  sqlite3_stmt* stmt = nullptr;
  bool have_partition = sqlite3_prepare_v2(db.get(), with_partition, -1, &stmt,
                                           nullptr) == SQLITE_OK;
  if (!have_partition) {
    if (sqlite3_prepare_v2(db.get(), without_partition, -1, &stmt, nullptr) !=
        SQLITE_OK) {
      out->warnings.Append(std::string("Cookie query failed: ") +
                           sqlite3_errmsg(db.get()));
      return;
    }
  }
  sqlite3_bind_int(stmt, 1, kMaxCookies);
  int skipped = 0;
  int partitioned = 0;
  while (sqlite3_step(stmt) == SQLITE_ROW) {
    if (have_partition && sqlite3_column_type(stmt, 11) != SQLITE_NULL &&
        sqlite3_column_bytes(stmt, 11) > 0) {
      ++partitioned;
      continue;
    }
    std::string host;
    if (const unsigned char* text = sqlite3_column_text(stmt, 0)) {
      host = reinterpret_cast<const char*>(text);
    }
    std::string name;
    if (const unsigned char* text = sqlite3_column_text(stmt, 1)) {
      name = reinterpret_cast<const char*>(text);
    }
    if (host.empty() || name.empty()) {
      continue;
    }
    std::string value;
    const void* blob = sqlite3_column_blob(stmt, 9);
    const int blob_size = sqlite3_column_bytes(stmt, 9);
    if (blob && blob_size > 0) {
      if (!have_secret) {
        ++skipped;
        continue;
      }
      // SAFETY: sqlite3_column_blob() returns blob_size bytes.
      base::span<const uint8_t> encrypted = UNSAFE_BUFFERS(base::span(
          reinterpret_cast<const uint8_t*>(blob),
          static_cast<size_t>(blob_size)));
      if (!DecryptChromeV10(secret, encrypted, &value)) {
        ++skipped;
        continue;
      }
      MaybeStripHostHash(host, &value);
    } else if (const unsigned char* plain = sqlite3_column_text(stmt, 10)) {
      value = reinterpret_cast<const char*>(plain);
    }
    CookieItem item;
    item.host = std::move(host);
    item.name = std::move(name);
    item.value = std::move(value);
    if (const unsigned char* path = sqlite3_column_text(stmt, 2)) {
      item.path = reinterpret_cast<const char*>(path);
    }
    if (item.path.empty()) {
      item.path = "/";
    }
    item.secure = sqlite3_column_int(stmt, 3) != 0;
    item.httponly = sqlite3_column_int(stmt, 4) != 0;
    item.creation = sqlite3_column_int64(stmt, 5);
    item.expires = sqlite3_column_int64(stmt, 6);
    item.last_access = sqlite3_column_int64(stmt, 7);
    item.same_site = sqlite3_column_int(stmt, 8);
    out->cookies.push_back(std::move(item));
  }
  sqlite3_finalize(stmt);
  if (skipped > 0) {
    out->warnings.Append("Skipped " + base::NumberToString(skipped) +
                         " Chrome cookies that could not be decrypted");
  }
  if (partitioned > 0) {
    out->warnings.Append(
        "Skipped " + base::NumberToString(partitioned) +
        " partitioned cookies. Unpartitioned cookies were imported.");
  }
}

base::FilePath FindCookieDb(const base::FilePath& dir) {
  const base::FilePath network = dir.Append("Network").Append("Cookies");
  if (base::PathExists(network)) {
    return network;
  }
  const base::FilePath legacy = dir.Append("Cookies");
  if (base::PathExists(legacy)) {
    return legacy;
  }
  return base::FilePath();
}

Payload ReadChrome(std::string profile_name, std::string secret, bool have_secret) {
  Payload out;
  base::FilePath root = ChromeRoot();
  if (root.empty() || !base::PathExists(root.Append("Local State"))) {
    out.error = "Google Chrome profile was not found";
    return out;
  }
  if (profile_name.empty()) {
    profile_name = ReadLastUsedProfile(root);
  }
  if (!ProfileNameOk(profile_name)) {
    out.error = "Chrome profile name is not allowed";
    return out;
  }
  base::FilePath dir = root.Append(profile_name);
  if (!base::DirectoryExists(dir)) {
    out.error = "Chrome profile directory does not exist: " + profile_name;
    return out;
  }
  out.profile_name = profile_name;
  ReadBookmarks(dir, &out);

  base::ScopedTempDir temp;
  if (!temp.CreateUniqueTempDir()) {
    out.warnings.Append("Could not create a temp directory for Chrome databases");
    secret.assign(secret.size(), '\0');
    return out;
  }
  base::FilePath history_src = dir.Append("History");
  if (base::PathExists(history_src)) {
    base::FilePath copy = temp.GetPath().Append("History");
    if (CopyDb(history_src, copy)) {
      ReadHistory(copy, &out);
    } else {
      out.warnings.Append("Could not copy Chrome History");
    }
  } else {
    out.warnings.Append("Chrome History was not found");
  }
  base::FilePath login_src = dir.Append("Login Data");
  if (base::PathExists(login_src)) {
    base::FilePath copy = temp.GetPath().Append("Login Data");
    if (CopyDb(login_src, copy)) {
      ReadPasswords(copy, secret, have_secret, &out);
    } else {
      out.warnings.Append("Could not copy Chrome Login Data");
    }
  } else {
    out.warnings.Append("Chrome Login Data was not found");
  }
  base::FilePath cookie_src = FindCookieDb(dir);
  if (!cookie_src.empty()) {
    base::FilePath copy = temp.GetPath().Append("Cookies");
    if (CopyDb(cookie_src, copy)) {
      ReadCookies(copy, secret, have_secret, &out);
    } else {
      out.warnings.Append("Could not copy Chrome Cookies");
    }
  } else {
    out.warnings.Append("Chrome Cookies database was not found");
  }
  out.extras = ReadChromeExtras(dir);
  secret.assign(secret.size(), '\0');
  return out;
}

base::Time ChromeTime(int64_t value) {
  if (value <= 0) {
    return base::Time();
  }
  return base::Time::FromDeltaSinceWindowsEpoch(base::Microseconds(value));
}

net::CookieSameSite MapSameSite(int value) {
  switch (value) {
    case 0:
      return net::CookieSameSite::NO_RESTRICTION;
    case 1:
      return net::CookieSameSite::LAX_MODE;
    case 2:
      return net::CookieSameSite::STRICT_MODE;
    default:
      return net::CookieSameSite::UNSPECIFIED;
  }
}

int AddBookmarks(bookmarks::BookmarkModel* model, const BookmarkItem& item,
                 const bookmarks::BookmarkNode* parent) {
  if (!parent) {
    return 0;
  }
  int count = 0;
  if (!item.url.empty()) {
    GURL url(item.url);
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
      return 0;
    }
    std::u16string title = base::UTF8ToUTF16(item.name.empty() ? item.url : item.name);
    model->AddURL(parent, parent->children().size(), title, url, nullptr,
                  std::nullopt, std::nullopt, /*added_by_user=*/true);
    return 1;
  }
  std::u16string title = base::UTF8ToUTF16(
      item.name.empty() ? std::string("Imported") : item.name);
  const bookmarks::BookmarkNode* folder =
      model->AddFolder(parent, parent->children().size(), title);
  for (const BookmarkItem& child : item.children) {
    count += AddBookmarks(model, child, folder);
  }
  return count;
}

void ApplyOnUi(Profile* profile,
               Payload payload,
               base::OnceCallback<void(ImportResult)> callback) {
  DCHECK(content::BrowserThread::CurrentlyOn(content::BrowserThread::UI));
  ImportResult result;
  result.warnings = std::move(payload.warnings);
  result.profile_name = payload.profile_name;
  if (!payload.error.empty()) {
    result.error = std::move(payload.error);
    std::move(callback).Run(std::move(result));
    return;
  }
  if (!profile) {
    result.error = "Browser profile is gone";
    std::move(callback).Run(std::move(result));
    return;
  }
  ApplyChromeExtras(profile, std::move(payload.extras), &result);

  if (bookmarks::BookmarkModel* model =
          BookmarkModelFactory::GetForBrowserContext(profile)) {
    if (!model->loaded()) {
      result.warnings.Append("Bookmark model is not loaded yet");
    } else if (const bookmarks::BookmarkNode* bar = model->bookmark_bar_node()) {
      const bookmarks::BookmarkNode* root = model->AddFolder(
          bar, bar->children().size(), u"Imported from Google Chrome");
      for (const BookmarkItem& item : payload.bookmark_roots) {
        result.bookmarks += AddBookmarks(model, item, root);
      }
    }
  } else {
    result.warnings.Append("Bookmark model is not available");
  }

  if (history::HistoryService* history =
          HistoryServiceFactory::GetForProfile(
              profile, ServiceAccessType::EXPLICIT_ACCESS)) {
    for (const HistoryItem& item : payload.history) {
      GURL url(item.url);
      if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
        continue;
      }
      base::Time when = ChromeTime(item.last_visit);
      if (when.is_null()) {
        when = base::Time::Now();
      }
      history->AddPage(url, when, history::SOURCE_BROWSED);
      if (!item.title.empty()) {
        history->SetPageTitle(url, base::UTF8ToUTF16(item.title));
      }
      ++result.history;
    }
  } else {
    result.warnings.Append("History service is not available");
  }

  scoped_refptr<password_manager::PasswordStoreInterface> store =
      ProfilePasswordStoreFactory::GetForProfile(
          profile, ServiceAccessType::EXPLICIT_ACCESS);
  if (store) {
    for (PasswordItem& item : payload.passwords) {
      GURL url(item.origin_url);
      if (!url.is_valid() || item.password.empty()) {
        item.password.assign(item.password.size(), '\0');
        continue;
      }
      password_manager::StoredCredential credential;
      credential.scheme = password_manager::PasswordForm::Scheme::kHtml;
      credential.type = password_manager::PasswordForm::Type::kImported;
      credential.in_store = password_manager::PasswordForm::Store::kProfileStore;
      credential.signon_realm =
          item.signon_realm.empty() ? url.spec() : item.signon_realm;
      credential.url = url;
      credential.username_value = base::UTF8ToUTF16(item.username);
      credential.password_value = password_manager::PasswordString(
          base::UTF8ToUTF16(item.password));
      base::Time created = ChromeTime(item.date_created);
      credential.date_created = created.is_null() ? base::Time::Now() : created;
      item.password.assign(item.password.size(), '\0');
      store->AddLogin(std::move(credential));
      ++result.passwords;
    }
  } else {
    result.warnings.Append("Password store is not available");
  }

  network::mojom::CookieManager* cookies = nullptr;
  if (content::StoragePartition* partition =
          profile->GetDefaultStoragePartition()) {
    cookies = partition->GetCookieManagerForBrowserProcess();
  }
  if (!cookies || payload.cookies.empty()) {
    if (!cookies) {
      result.warnings.Append("Cookie manager is not available");
    }
    result.ok = true;
    std::move(callback).Run(std::move(result));
    return;
  }

  struct PendingCookie {
    std::unique_ptr<net::CanonicalCookie> cookie;
    GURL source;
  };
  std::vector<PendingCookie> pending;
  pending.reserve(payload.cookies.size());
  for (const CookieItem& item : payload.cookies) {
    std::string host = item.host;
    std::string domain;
    if (!host.empty() && host[0] == '.') {
      domain = host;
      host.erase(0, 1);
    }
    if (host.empty()) {
      continue;
    }
    GURL source((item.secure ? "https://" : "http://") + host + "/");
    if (!source.is_valid()) {
      continue;
    }
    base::Time creation = ChromeTime(item.creation);
    if (creation.is_null()) {
      creation = base::Time::Now();
    }
    base::Time expiration = ChromeTime(item.expires);
    base::Time last_access = ChromeTime(item.last_access);
    if (last_access.is_null()) {
      last_access = creation;
    }
    net::CookieInclusionStatus status;
    std::unique_ptr<net::CanonicalCookie> cookie =
        net::CanonicalCookie::CreateSanitizedCookie(
            source, item.name, item.value, domain, item.path, creation,
            expiration, last_access, item.secure, item.httponly,
            MapSameSite(item.same_site), net::COOKIE_PRIORITY_MEDIUM,
            std::nullopt, &status);
    if (!cookie) {
      continue;
    }
    pending.push_back(PendingCookie{std::move(cookie), source});
  }
  if (pending.empty()) {
    result.ok = true;
    std::move(callback).Run(std::move(result));
    return;
  }
  auto shared = std::make_shared<ImportResult>(std::move(result));
  auto remaining = std::make_shared<int>(static_cast<int>(pending.size()));
  auto done = std::make_shared<base::OnceCallback<void(ImportResult)>>(
      std::move(callback));
  for (const PendingCookie& item : pending) {
    cookies->SetCanonicalCookie(
        *item.cookie, item.source, net::CookieOptions::MakeAllInclusive(),
        base::BindOnce(
            [](std::shared_ptr<ImportResult> result,
               std::shared_ptr<int> remaining,
               std::shared_ptr<base::OnceCallback<void(ImportResult)>> done,
               net::CookieAccessResult access) {
              if (access.status.IsInclude()) {
                ++result->cookies;
              }
              if (--(*remaining) == 0) {
                result->ok = true;
                std::move(*done).Run(std::move(*result));
              }
            },
            shared, remaining, done));
  }
}

}  // namespace

base::DictValue ImportResult::ToDict() const {
  base::DictValue dict;
  dict.Set("ok", ok);
  if (!error.empty()) {
    dict.Set("error", error);
  }
  dict.Set("profile", profile_name);
  dict.Set("bookmarks", bookmarks);
  dict.Set("history", history);
  dict.Set("passwords", passwords);
  dict.Set("cookies", cookies);
  dict.Set("extensions", extensions);
  dict.Set("tabs", tabs);
  dict.Set("tabGroups", tab_groups);
  dict.Set("warnings", warnings.Clone());
  return dict;
}

void ImportChromeProfile(Profile* target,
                         const std::string& chrome_profile,
                         base::OnceCallback<void(ImportResult)> callback) {
  DCHECK(content::BrowserThread::CurrentlyOn(content::BrowserThread::UI));
  std::string secret;
  std::string keychain_error;
  const bool have_secret =
      ReadChromeSafeStorageSecret(&secret, &keychain_error);
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&ReadChrome, chrome_profile, std::move(secret), have_secret),
      base::BindOnce(
          [](Profile* profile, std::string keychain_error, bool have_secret,
             base::OnceCallback<void(ImportResult)> callback, Payload payload) {
            if (!have_secret && !keychain_error.empty()) {
              payload.warnings.Append(keychain_error);
            }
            ApplyOnUi(profile, std::move(payload), std::move(callback));
          },
          target, keychain_error, have_secret, std::move(callback)));
}

}  // namespace agent_browser
