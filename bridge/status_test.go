package main

import (
	"encoding/json"
	"net"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestHealthAndStatusDropbearProbeAndNoSecretLeak(t *testing.T) {
	dir := t.TempDir()
	secretToken := "super-secret-access-token-value-99999"
	tokensPath := filepath.Join(dir, "tokens.json")
	if err := os.WriteFile(tokensPath, []byte(`{"accessToken":"`+secretToken+`","_client_id":"secret-client-id"}`), 0o600); err != nil {
		t.Fatal(err)
	}
	cfgPath := filepath.Join(dir, "config.json")
	if err := os.WriteFile(cfgPath, []byte(`{"tv":{"model":"50A51HUV","firmware":"09.01O.P0813","soc":"MTK9602"}}`), 0o644); err != nil {
		t.Fatal(err)
	}
	hostsPath := filepath.Join(dir, "hosts")
	if err := os.WriteFile(hostsPath, []byte("127.0.0.1 localhost\n0.0.0.0 ota.hismarttv.com\n"), 0o644); err != nil {
		t.Fatal(err)
	}
	resolvPath := filepath.Join(dir, "resolv.conf")
	if err := os.WriteFile(resolvPath, []byte("nameserver 192.168.0.2\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	ln, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	defer ln.Close()
	go func() {
		for {
			c, err := ln.Accept()
			if err != nil {
				return
			}
			c.Close()
		}
	}()

	b := NewBridge("127.0.0.1:36669", 8770, nil, dir, tokensPath, cfgPath)
	h := &Handler{
		b:          b,
		assets:     dir,
		sshAddr:    ln.Addr().String(),
		hostsPath:  hostsPath,
		resolvPath: resolvPath,
	}

	// 1. /health with Dropbear listener open
	for _, endpoint := range []string{"/health", "/api/health"} {
		req := httptest.NewRequest("GET", endpoint, nil)
		rec := httptest.NewRecorder()
		h.ServeHTTP(rec, req)
		if rec.Code != 200 {
			t.Fatalf("%s: status=%d", endpoint, rec.Code)
		}
		body := rec.Body.String()
		if strings.Contains(body, secretToken) || strings.Contains(body, "secret-client-id") {
			t.Fatalf("%s leaked token/client secret: %s", endpoint, body)
		}
		var out map[string]any
		if err := json.Unmarshal([]byte(body), &out); err != nil {
			t.Fatalf("%s invalid json: %v", endpoint, err)
		}
		if out["ok"] != true || out["paired"] != true {
			t.Fatalf("%s unexpected ok/paired: %v", endpoint, out)
		}
		db := out["dropbear"].(map[string]any)
		if db["listening"] != true {
			t.Fatalf("%s expected dropbear listening=true, got %v", endpoint, db)
		}
	}

	// 2. /api/status aggregates all fields cleanly with zero secret leakage
	req := httptest.NewRequest("GET", "/api/status", nil)
	rec := httptest.NewRecorder()
	h.ServeHTTP(rec, req)
	if rec.Code != 200 {
		t.Fatalf("/api/status: status=%d", rec.Code)
	}
	body := rec.Body.String()
	if strings.Contains(body, secretToken) || strings.Contains(body, "secret-client-id") {
		t.Fatalf("/api/status leaked token/client secret: %s", body)
	}
	var st map[string]any
	if err := json.Unmarshal([]byte(body), &st); err != nil {
		t.Fatalf("/api/status invalid json: %v", err)
	}
	ota := st["ota"].(map[string]any)
	if ota["blocked"] != true || ota["dnsSinkhole"] != true {
		t.Fatalf("expected ota blocked=true dnsSinkhole=true, got %v", ota)
	}
	tv := st["tv"].(map[string]any)
	if tv["model"] != "50A51HUV" || tv["firmware"] != "09.01O.P0813" {
		t.Fatalf("unexpected tv metadata: %v", tv)
	}

	// 3. After closing listener, /health reports listening=false
	ln.Close()
	req2 := httptest.NewRequest("GET", "/health", nil)
	rec2 := httptest.NewRecorder()
	h.ServeHTTP(rec2, req2)
	var out2 map[string]any
	if err := json.Unmarshal(rec2.Body.Bytes(), &out2); err != nil {
		t.Fatal(err)
	}
	db2 := out2["dropbear"].(map[string]any)
	if db2["listening"] != false {
		t.Fatalf("expected dropbear listening=false after close, got %v", db2)
	}
}
