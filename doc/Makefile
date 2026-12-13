# Documentazione: registro dei plugin -> README + sito SEAM.
.PHONY: doc publish test shots promote check

# Il Makefile vive in doc/, e `make -C doc` esegue con CWD=doc/:
# il percorso relativo si conta da li, non dalla radice del repo.
SITE ?= ../../../blog/s-e-a-m.github.io

doc: ;	@python3 scripts/render-readme.py

publish: doc ; @python3 scripts/publish.py $(SITE)

test: ; @scripts/test-doc.sh

# ─── Screenshot delle finestre (tools/seam-host) ────────────────────────────
# `make -C doc shots` fotografa l'editor vero di ogni plugin compilato in
# $(BUNDLES) e scrive ../docs/img/auto/<nome>.png a 2x. Ogni immagine dipende
# dal binario del bundle e dal suo .uidesc: al primo giro le fa tutte, poi
# solo quelle dei plugin nuovi o ricompilati. docs/img/auto/ e' ignorata da
# git: le immagini si guardano li', e `make -C doc promote P=<nome>` copia
# quella approvata in ../docs/img/<nome>.png, che il sito pubblica.
SEAM_HOST ?= ../build/bin/Release/seam-host
BUNDLES   ?= ../build/VST3/Release
AUTO      ?= ../docs/img/auto
# Solo i bundle che hanno un plugin in ../plugins: un bundle rimasto nella
# cartella di build da un plugin rinominato (inphirev -> alogos) viene
# saltato con un avviso, invece di fermare tutto con "No rule to make target".
BUILT     := $(notdir $(basename $(wildcard $(BUNDLES)/*.vst3)))
PLUGINS   := $(foreach p,$(BUILT),$(if $(wildcard ../plugins/$(p)/resource/$(p).uidesc),$(p)))
STALE     := $(filter-out $(PLUGINS),$(BUILT))

ifneq ($(filter shots,$(MAKECMDGOALS)),)
$(foreach p,$(STALE),$(warning shots: $(p).vst3 has no plugins/$(p)/resource/$(p).uidesc, skipped))
endif

shots: $(PLUGINS:%=$(AUTO)/%.png)

# Il nome del plugin compare due volte in ogni prerequisito, e in una regola
# a pattern GNU Make sostituisce solo il primo %: serve l'espansione
# secondaria, con $$* al posto di %.
.SECONDEXPANSION:
$(AUTO)/%.png: $(BUNDLES)/$$*.vst3/Contents/MacOS/$$* ../plugins/$$*/resource/$$*.uidesc
	@mkdir -p $(@D)
	$(SEAM_HOST) shot $(BUNDLES)/$*.vst3 -o $@

promote:
	@test -n "$(P)" || { echo "usage: make -C doc promote P=<nome>" >&2; exit 1; }
	@test -f $(AUTO)/$(P).png || { echo "$(AUTO)/$(P).png non esiste: prima make -C doc shots" >&2; exit 1; }
	cp $(AUTO)/$(P).png ../docs/img/$(P).png

# ─── Controlli dei plugin (tools/seam-host check) ───────────────────────────
# `make -C doc check` fa girare la matrice standard (tools/seam-host/scenarios)
# su ogni plugin compilato e scrive ../build/check/<nome>/: check.json, gli
# estratti wav e report.md con le figure. Incrementale come shots: rifa' solo
# i plugin ricompilati, e tutti quando cambiano gli scenari o seam-host. Un cancello rosso
# (codice 4) non ferma make: il rapporto serve proprio allora.
# Il rapporto vuole numpy e matplotlib: il .venv del progetto
# (python3 -m venv .venv && .venv/bin/pip install -r requirements.txt).
PYTHON    ?= ../.venv/bin/python
CHECKDIR  ?= ../build/check
SCENARIOS := $(wildcard ../tools/seam-host/scenarios/*.scn)
CHECKED   := $(foreach p,$(BUILT),$(if $(wildcard ../plugins/$(p)/CMakeLists.txt),$(p)))

check: $(CHECKED:%=$(CHECKDIR)/%/report.md)
# check.json e' un prodotto, non un intermedio: make non deve cancellarlo.
.PRECIOUS: $(CHECKDIR)/%/check.json

$(CHECKDIR)/%/check.json: $(BUNDLES)/$$*.vst3/Contents/MacOS/$$* $(SCENARIOS) $(SEAM_HOST)
	@rm -rf $(@D) && mkdir -p $(@D)
	$(SEAM_HOST) check $(BUNDLES)/$*.vst3 -o $(@D) || test $$? -eq 4

$(CHECKDIR)/%/report.md: $(CHECKDIR)/%/check.json ../tools/seam-check-report.py
	$(PYTHON) ../tools/seam-check-report.py $(@D)
