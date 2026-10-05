# Webserver

A simple web service that lists the files stored by the upload server, with their transfer status.

It reads the same directory given to the upload server, which contains:

- `files/` the uploaded files
- `lbt/` one `<name>.lbt` file for each transfer that has not finished yet

A file is `transferring` while its `.lbt` file exists, and `available` otherwise.

## Running

```bash
go run main.go [-p port] [directory]
```

| Argument    | Description                        | Default |
| ----------- | ---------------------------------- | ------- |
| `-p`        | Port to listen on                  | `8080`  |
| `directory` | Directory used by the upload server | `$HOME` |

Go version used: go1.27.1

## Endpoints

| Method | Path     | Description                                      |
| ------ | -------- | ------------------------------------------------ |
| `GET`  | `/files` | Returns the stored files and their status as JSON |

### Example

```bash
go run main.go -p 8080 ~/backup
curl http://localhost:8080/files
```

```json
[
  {
    "name": "report.pdf",
    "size": 3000,
    "status": "available"
  },
  {
    "name": "video.mp4",
    "size": 30555136,
    "status": "transferring"
  }
]
```

For a file still in transfer, `size` is the number of bytes received so far.
