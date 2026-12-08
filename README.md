# oran-sim-testbed

Ambiente O-RAN simulado baseado no
[ns-O-RAN-flexric](https://github.com/Orange-OpenSource/ns-O-RAN-flexric),
com ns-3/mmWave-LENA, FlexRIC, E2SIM e a GUI RIC-TaaP Studio.
Testado em Ubuntu 22.04.

## 1. Instalação

### Dependências

```bash
sudo apt update
sudo apt install -y build-essential git cmake cmake-curses-gui autoconf automake libtool \
  bison flex libsctp-dev libpcre2-dev python3 python3-dev python3-pip swig pkg-config \
  gcc-12 g++-12 libcurl4-openssl-dev nlohmann-json3-dev libboost-dev \
  libsqlite3-dev libeigen3-dev python3-influxdb
```

### ASN1C

O FlexRIC precisa deste fork do ASN1C. 

```bash
cd ~
git clone https://github.com/mouse07410/asn1c.git
cd asn1c
git checkout 940dd5fa9f3917913fd487b13dfddfacd0ded06e
autoreconf -iv
./configure --prefix=/opt/asn1c-flexric
make -j"$(nproc)"
sudo make install
```

### FlexRIC

```bash
cd ~
git clone https://gitlab.eurecom.fr/mosaic5g/flexric.git
cd flexric
git checkout f56d4487507c7ace392f1ec3f598e7eeda670acc
mkdir build && cd build
CC=gcc-12 CXX=g++-12 cmake .. \
  -DE2AP_VERSION=E2AP_V1 \
  -DKPM_VERSION=KPM_V3_00 \
  -DASN1C_EXEC_PATH=/opt/asn1c-flexric/bin/asn1c
make -j"$(nproc)"
sudo make install
sudo ldconfig
```

O RIC escuta no IP definido em `/usr/local/etc/flexric/flexric.conf`. Ele precisa ser igual ao `e2TermIp` usado na GUI:

```bash
sudo sed -i 's/^NEAR_RIC_IP *=.*/NEAR_RIC_IP = <IP_DA_VM>/' /usr/local/etc/flexric/flexric.conf
```

### Este repositório

```bash
cd ~
git clone https://github.com/1valcl3b/oran-sim-testbed.git
```

### E2SIM

```bash
cd ~/oran-sim-testbed/e2sim-kpmv3/e2sim
mkdir -p build
sudo ./build_e2sim.sh 2
```

### ns-3

```bash
cd ~/oran-sim-testbed/mmwave-LENA-oran
./ns3 configure --disable-examples
./ns3 build
```

Na saída do `configure`, `mmwave`, `nr` e `oran-interface` devem aparecer em "Modules configured to be built". 

### Docker e GUI

```bash
curl https://get.docker.com | sudo bash
chmod 777 /var/run/docker.sock
```

```bash
cd ~/oran-sim-testbed/mmwave-LENA-oran/GUI
sed -i 's/NS3_HOST=.*/NS3_HOST=<IP_DA_VM>/' docker-compose.yml
docker compose up -d --build
```

O `NS3_HOST` é configuração local. Para o git não mostrar o arquivo como modificado:

```bash
cd ~/oran-sim-testbed
git update-index --skip-worktree mmwave-LENA-oran/GUI/docker-compose.yml
```

## 2. Execução

Abra um terminal para cada processo.

RIC (FlexRIC):

```bash
cd ~/flexric/build/examples/ric
./nearRT-RIC
```

Acionador da simulação. 

```bash
cd ~/oran-sim-testbed/mmwave-LENA-oran
python3 gui_trigger.py
```

Opcional, usar ssh tunelado. Mudar endereço IP 

```
ssh -N -L 8000:192.168.121.234:8000 -L 3000:192.168.121.234:3000 cleb@192.168.100.17
```

Abra a GUI em `http://<IP_DA_VM>:8000`, escolha o cenário e clique em **Start new**.

- Sem FlexRIC: desmarque *Connect to FlexRIC*.
- Com FlexRIC: marque a opção e use `e2TermIp = <IP_DA_VM>`, o mesmo valor de `NEAR_RIC_IP`. Se forem diferentes, o ns-3 termina com `Connection refused`.

No modo FlexRIC, inicie o xApp depois que o ns-3 conectar ao RIC:

```bash
cd ~/flexric/build/examples/xApp/c/orange
./xapp_kpm_rc_Enhanced
```


