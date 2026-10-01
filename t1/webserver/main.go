package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"net/http"
	"os"
)

type FileNode struct {
	Name     string     `json:"name"`
	Path     string     `json:"path"`
	Type     string     `json:"type"`
	Size     int64      `json:"size"`
	Children []FileNode `json:"children,omitempty"`
}

func buildPathNode(path string) (FileNode, error) {
	info, err := os.Stat(path)
	if err != nil {
		return FileNode{}, err
	}

	node := FileNode{
		Name: info.Name(),
		Path: path,
	}

	if info.IsDir() {
		node.Type = "directory"
		entries, _ := os.ReadDir(path)
		for _, e := range entries {
			childNode, _ := buildPathNode(path + "/" + e.Name())

			node.Children = append(node.Children, childNode)

		}

		var size int64 = 0
		for _, c := range node.Children {
			size += c.Size
		}
		node.Size = size

		return node, nil
	} else {
		node.Type = "file"
		node.Size = info.Size()

		return node, nil
	}
}

func listHandler(w http.ResponseWriter, r *http.Request) {
	if r.Method != http.MethodGet {
		http.Error(w, "method not allowed", http.StatusMethodNotAllowed)
		return
	}

	node, err := buildPathNode("./root")
	if err != nil {
		http.Error(w, err.Error(), http.StatusInternalServerError)
		return
	}

	w.Header().Set("Content-Type", "application/json")
	enc := json.NewEncoder(w)
	enc.SetIndent("", "  ")
	enc.Encode(node)
}

func main() {
	port := flag.Int("p", 8080, "port to listen on")
	flag.Parse()

	http.HandleFunc("/list", listHandler)

	addr := fmt.Sprintf(":%d", *port)
	fmt.Printf("listening on %s\n", addr)
	if err := http.ListenAndServe(addr, nil); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
