# Webserver

A simple web service that returns a JSON object describing the internal structure of the local `./root` directory.

## Running

```bash
go run main.go -p <port>
```

| Flag | Description            |
| ---- | ---------------------- |
| `-p` | Port to listen on      |

## Endpoints

| Method | Path    | Description                                   |
| ------ | ------- | --------------------------------------------- |
| `GET`  | `/list` | Returns the directory tree of `./root` as JSON |

### Example

```bash
go run main.go -p 8080
curl http://localhost:8080/list
```

go1.27.1