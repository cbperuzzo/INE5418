package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"net/http"
	"os"
	"path/filepath"
)

const (
	statusAvailable    = "available"
	statusTransferring = "transferring"
)

type FileInfo struct {
	Name   string `json:"name"`
	Size   int64  `json:"size"`
	Status string `json:"status"`
}

var filesDir string
var lbtDir string

func listFiles() ([]FileInfo, error) {
	files := []FileInfo{}
	entries, err := os.ReadDir(filesDir)
	if os.IsNotExist(err) {
		return files, nil
	}
	if err != nil {
		return nil, err
	}

	for _, e := range entries {
		if e.IsDir() {
			continue
		}
		info, err := e.Info()
		if err != nil {
			continue
		}

		status := statusAvailable
		if _, err := os.Stat(filepath.Join(lbtDir, e.Name()+".lbt")); err == nil {
			status = statusTransferring
		}

		files = append(files, FileInfo{
			Name:   e.Name(),
			Size:   info.Size(),
			Status: status,
		})
	}
	return files, nil
}

func filesHandler(w http.ResponseWriter, r *http.Request) {
	if r.Method != http.MethodGet {
		http.Error(w, "method not allowed", http.StatusMethodNotAllowed)
		return
	}

	files, err := listFiles()
	if err != nil {
		http.Error(w, err.Error(), http.StatusInternalServerError)
		return
	}

	w.Header().Set("Content-Type", "application/json")
	enc := json.NewEncoder(w)
	enc.SetIndent("", "  ")
	enc.Encode(files)
}

func main() {
	port := flag.Int("p", 8080, "port to listen on")
	flag.Usage = func() {
		fmt.Fprintf(os.Stderr, "usage: %s [-p port] [directory]   (defaults: 8080, $HOME)\n", os.Args[0])
	}
	flag.Parse()

	if flag.NArg() > 1 {
		flag.Usage()
		os.Exit(1)
	}
	dir := os.Getenv("HOME")
	if flag.NArg() == 1 {
		dir = flag.Arg(0)
	}
	filesDir = filepath.Join(dir, "files")
	lbtDir = filepath.Join(dir, "lbt")

	http.HandleFunc("/files", filesHandler)

	addr := fmt.Sprintf(":%d", *port)
	fmt.Printf("listening on %s, reading files from %s\n", addr, filesDir)
	if err := http.ListenAndServe(addr, nil); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
