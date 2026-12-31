# The chemistry packs (docs/CHEMISTRY.md), made into C++ tables by chemgen.py
chem_packs = [ 'core', 'inorganic', 'organic', 'nuclear', 'minerals' ]
chem_inputs = [ 'chemgen.py', '../elements/meson.build' ]
foreach pack : chem_packs
	chem_inputs += [ 'packs/' + pack + '.toml', 'packs/' + pack + '.rxn' ]
endforeach

simulation_files += [
	files('Reactions.cpp'),
	custom_target(
		'reaction-tables',
		output: 'ReactionTables.h',
		command: [ import('python').find_installation(), files('chemgen.py'), 'generate', '@OUTPUT@' ],
		depend_files: files(chem_inputs),
	),
]
