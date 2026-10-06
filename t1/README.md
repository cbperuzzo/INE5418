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
├── webserver/   main.go
└── tests/       scripts de teste (send.sh, upserver.sh, upweb.sh, clean.sh)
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

## Testes

A pasta `tests/` tem scripts que já usam a configuração padrão: servidor de upload na porta 9000, servidor web na porta 8080 e os dois usando `tests/temp` como diretório de armazenamento. Os scripts podem ser executados de qualquer pasta.

| Script | O que faz |
| --- | --- |
| `upserver.sh` | compila (se necessário) e sobe o servidor de upload na porta 9000, guardando os arquivos em `tests/temp` |
| `upweb.sh` | sobe o servidor web na porta 8080, lendo `tests/temp` |
| `send.sh <arquivo>` | compila (se necessário) e envia o arquivo para `127.0.0.1:9000` |
| `clean.sh` | apaga tudo dentro de `tests/temp` (arquivos recebidos e `.lbt`) |

Os servidores rodam em primeiro plano e são encerrados com Ctrl+C.

### Arquivos de teste

Os testes usam arquivos com conteúdo aleatório. Se eles não estiverem em `tests/`, podem ser gerados com:

```bash
cd tests
head -c 100M /dev/urandom > 100m.test
head -c 500M /dev/urandom > 500m.test
head -c 2G /dev/urandom > 2g.test
```

### Envio simples

Em três terminais, dentro de `tests/`:

```bash
# terminal 1
./upserver.sh

# terminal 2
./upweb.sh

# terminal 3
./send.sh 100m.test
cmp 100m.test temp/files/100m.test && echo "arquivo idêntico"
curl http://localhost:8080/files          # ou abra http://localhost:8080/files no navegador
```

O caminho passado ao `send.sh` é mantido no servidor: `./send.sh 100m.test` executado em `tests/` grava `tests/temp/files/100m.test`.

### Retomada após interrupção

```bash
./send.sh 500m.test                       # interrompa com Ctrl+C no meio do envio
curl http://localhost:8080/files          # 500m.test aparece como "transferring"
cat temp/lbt/500m.test.lbt                # bytes já recebidos
./send.sh 500m.test                       # depois de uns 6 s: "resuming from byte ..."
cmp 500m.test temp/files/500m.test && echo "arquivo idêntico"
```

Se o comando for repetido antes de uns 6 segundos, o servidor ainda não percebeu a queda do cliente e responde `file is being transferred by another client, try again in a few seconds`; basta esperar e repetir.

### Clientes concorrentes

```bash
./send.sh 100m.test & ./send.sh 500m.test & ./send.sh 2g.test & wait
```

O log do servidor (terminal 1) mostra as três transferências começando antes de qualquer uma terminar.

### Limpeza

```bash
./clean.sh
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
