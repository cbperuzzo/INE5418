# Transferência de Arquivos Distribuída

INE5418 – Computação Distribuída (UFSC, 2026/2) – Trabalho 1

## Integrantes

- Arthur Marraui (24100604)
- Caetano Borba Peruzzo (24102642)
- Joao Pedro Darabas Cardoso (24204069)

## Visão geral

Serviço de backup que faz upload de arquivos sobre UDP com o algoritmo Stop and Wait. O sistema é formado por três programas independentes:

| Programa | Linguagem | Pasta | Função |
| --- | --- | --- | --- |
| `client` | C | `client/` | envia um arquivo para o servidor de upload |
| `server` | C | `server/` | recebe arquivos de vários clientes ao mesmo tempo (uma thread por transferência) |
| `webserver` | Go | `webserver/` | API REST `GET /files` que lista os arquivos recebidos e o status de cada um |

O código usado tanto pelo cliente quanto pelo servidor (estruturas dos pacotes e funções auxiliares) fica em `common/`.

```
.
├── Makefile
├── common/      protocol.h, protocol.c
├── client/      client.c
├── server/      server.c
└── webserver/   main.go
```

## Requisitos

- Linux
- `gcc` e `make` (testado com gcc 14.2.0)
- Go (testado com go1.27.1), apenas para o servidor web ([guia de instalação](https://go.dev/doc/install))

O cliente e o servidor usam apenas a biblioteca padrão de C, sockets Berkeley e pthreads.

## Compilação

Na raiz do projeto:

```bash
make
```

Isso gera dois executáveis:

- `client/client`
- `server/server`

Para apagar os executáveis:

```bash
make clean
```

O servidor web não precisa ser compilado antes; ele roda direto com `go run`. Para gerar um executável, use `cd webserver && go build -o webserver main.go`.

## Execução

### Servidor de upload

```bash
./server/server [porta] [diretório]
```

| Argumento | Padrão | Descrição |
| --- | --- | --- |
| `porta` | `9000` | porta UDP onde o servidor recebe os pedidos |
| `diretório` | `$HOME` | diretório onde os arquivos recebidos são guardados (precisa existir) |

Dentro do diretório informado, o servidor cria duas subpastas:

- `files/` – os arquivos recebidos, na mesma estrutura de pastas do caminho informado ao cliente (ex.: `docs/relatorio.pdf` vira `files/docs/relatorio.pdf`)
- `lbt/` – para cada transferência ainda não concluída, um arquivo `<caminho>.lbt` com o número de bytes já recebidos. Ele é apagado quando a transferência termina.

Exemplo:

```bash
mkdir -p ~/backup
./server/server 9000 ~/backup
```

### Cliente

```bash
./client/client <ip-do-servidor[:porta]> <caminho-do-arquivo>
```

| Argumento | Descrição |
| --- | --- |
| `ip-do-servidor[:porta]` | endereço IPv4 do servidor; se a porta for omitida, usa `9000` |
| `caminho-do-arquivo` | arquivo a enviar (no máximo 4 GB). O caminho relativo é mantido no servidor; caminhos com `..` são recusados |

Exemplos:

```bash
./client/client 192.168.0.10 docs/relatorio.pdf
./client/client 192.168.0.10:9000 video.mp4
```

Durante o envio, o cliente mostra o progresso em bytes. Se o envio for interrompido (Ctrl+C, queda do processo ou da rede), basta executar o mesmo comando de novo: o servidor informa quantos bytes já tem e o cliente continua a partir desse ponto, sem duplicar nem corromper o arquivo.

O servidor espera cerca de 6 segundos sem receber nada antes de considerar o cliente desconectado. Se o envio for retomado antes disso, o servidor responde `file is being transferred by another client, try again in a few seconds`; é só esperar alguns segundos e repetir o comando.

### Servidor web

```bash
cd webserver
go run main.go [-p porta] [diretório]
```

| Argumento | Padrão | Descrição |
| --- | --- | --- |
| `-p` | `8080` | porta HTTP |
| `diretório` | `$HOME` | o mesmo diretório usado pelo servidor de upload |

Para ver a listagem, abra `http://localhost:8080/files` no navegador ou use o `curl`:

```bash
curl http://localhost:8080/files
```

Resposta:

```json
[
  {
    "path": "docs/relatorio.pdf",
    "size": 3000,
    "status": "available"
  },
  {
    "path": "video.mp4",
    "size": 30555136,
    "status": "transferring"
  }
]
```

- `status` é `transferring` enquanto existir o arquivo `.lbt` correspondente, e `available` depois que a transferência termina.
- Para um arquivo em transferência, `size` é o número de bytes já recebidos.

## Exemplo completo

Em três terminais, a partir da raiz do projeto:

```bash
# terminal 1: servidor de upload
make
mkdir -p ~/backup
./server/server 9000 ~/backup

# terminal 2: servidor web
cd webserver && go run main.go -p 8080 ~/backup

# terminal 3: cliente
head -c 100M /dev/urandom > teste.bin
./client/client 127.0.0.1 teste.bin
cmp teste.bin ~/backup/files/teste.bin && echo "arquivo idêntico"

# listagem do servidor web (ou abra http://localhost:8080/files no navegador)
curl http://localhost:8080/files
```

Para testar a retomada, interrompa o cliente com Ctrl+C no meio do envio, confira com `curl http://localhost:8080/files` (ou no navegador) que o arquivo aparece como `transferring`, espere alguns segundos e execute o mesmo comando do cliente de novo.

Para testar clientes concorrentes, execute vários clientes ao mesmo tempo, por exemplo em terminais diferentes ou com `&`:

```bash
./client/client 127.0.0.1 a.bin & ./client/client 127.0.0.1 b.bin & wait
```

## Protocolo (resumo)

Todos os pacotes começam com um byte de tipo:

| Pacote | Direção | Conteúdo |
| --- | --- | --- |
| `REQUEST_SEND` | cliente → servidor | caminho do arquivo e tamanho total |
| `SEND_ACC` | servidor → cliente | byte a partir do qual o cliente deve enviar (0 ou o ponto de retomada) |
| `DATA` | cliente → servidor | número de sequência e até 1024 bytes do arquivo |
| `ACK` | servidor → cliente | número de sequência do próximo pacote esperado |
| `ERROR` | servidor → cliente | mensagem de erro |

1. O cliente envia `REQUEST_SEND` para a porta principal do servidor.
2. O servidor cria uma thread com um socket próprio, em uma porta escolhida pelo sistema, e responde `SEND_ACC` a partir dele. Daí em diante o cliente conversa só com essa thread, o que permite atender vários clientes ao mesmo tempo.
3. O cliente envia um `DATA` por vez e só passa ao próximo depois de receber o `ACK` correspondente. Se o `ACK` não chegar em 1 segundo, o mesmo pacote é reenviado, até 5 vezes.
4. A cada pacote gravado, o servidor atualiza o arquivo `.lbt`. Ao terminar, apaga o `.lbt`.

O cliente mantém em memória apenas um pacote de 1024 bytes do arquivo por vez, dentro do limite de 32 kB do enunciado.
