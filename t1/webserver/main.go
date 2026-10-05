/*
authors:
Arthur Marraui (24100604)
Caetano Borba Peruzzo (24102642)
Joao Pedro Darabas Cardoso (24204069)
*/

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
	typeFile           = "file"
	typeDirectory      = "directory"
)

type FileInfo struct {
	Path   string `json:"path"`
	Type   string `json:"type"`
	Size   int64  `json:"size"`
	Status string `json:"status,omitempty"`
}

var filesDir string
var lbtDir string

func listFiles() ([]FileInfo, error) {
	files := []FileInfo{}
	if _, err := os.Stat(filesDir); os.IsNotExist(err) {
		return files, nil
	}

	err := filepath.WalkDir(filesDir, func(path string, e os.DirEntry, err error) error {
		if err != nil || path == filesDir {
			return nil
		}
		rel, err := filepath.Rel(filesDir, path)
		if err != nil {
			return nil
		}

		if e.IsDir() {
			entries, err := os.ReadDir(path)
			if err == nil && len(entries) == 0 {
				files = append(files, FileInfo{
					Path: rel,
					Type: typeDirectory,
				})
			}
			return nil
		}

		info, err := e.Info()
		if err != nil {
			return nil
		}

		status := statusAvailable
		if _, err := os.Stat(filepath.Join(lbtDir, rel+".lbt")); err == nil {
			status = statusTransferring
		}

		files = append(files, FileInfo{
			Path:   rel,
			Type:   typeFile,
			Size:   info.Size(),
			Status: status,
		})
		return nil
	})
	return files, err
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
