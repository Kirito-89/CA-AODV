# CA-AODV: Congestion-Aware AODV Extension for NS-3

This project implements a Congestion-Aware AODV (CA-AODV) routing protocol inside NS-3 and includes baseline and enhanced simulation scripts.

---

## Project File Structure

### **Place inside `src/aodv/model/`:**
- `ca-aodv-routing-protocol.cc`
- `ca-aodv-routing-protocol.h`

### **Place inside `scratch/`:**
- `project-baseline.cc`
- `ca-aodv-test.cc`

### **Directory layout**

```text
ns-3.xx/
├── src/
│   └── aodv/
│       └── model/
│           ├── ca-aodv-routing-protocol.cc
│           └── ca-aodv-routing-protocol.h
└── scratch/
    ├── project-baseline.cc
    └── ca-aodv-test.cc
```



---

#  1. Install & Build NS-3

### **Install dependencies**
```bash
sudo apt update
sudo apt install -y gcc g++ python3 python3-pip \
    git mercurial cmake ninja-build \
    qtbase5-dev qtchooser qt5-qmake qtbase5-dev-tools \
    libgtk-3-dev libxml2 libxml2-dev \
    curl wget unzip
```
### **Doenload Ns3**
```bash
git clone https://gitlab.com/nsnam/ns-3-allinone.git
cd ns-3-allinone
./download.py -n ns-3.39
```
### **build Ns3**
```bash
./build.py --enable-examples --enable-tests
```
### **Add Custom Protocol Files**
```bash
cp ca-aodv-routing-protocol.cc ns-3.39/src/aodv/model/
cp ca-aodv-routing-protocol.h  ns-3.39/src/aodv/model/
```
### **Add Simulation Files**
```bash
cp project-baseline.cc ns-3.39/scratch/
cp ca-aodv-test.cc     ns-3.39/scratch/
```
### **Rebuild NS-3**
```bash
cd ns-3-allinone/ns-3.39
./ns3 build
```

### **Run the Simulations**
### **Baseline AODV**
```bash
./ns3 --run "project-baseline"
```

### **CA-AODV Experiment**
```bash
./ns3 --run "ca-aodv-test"
```
