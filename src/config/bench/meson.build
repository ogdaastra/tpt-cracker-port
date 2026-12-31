bench_conf_data = conf_data
bench_conf_data.set('FONTEDITOR', false)
bench_conf_data.set('RENDERER', true)
bench_conf_data.set('LUACONSOLE', false)
bench_conf_data.set('NOHTTP', true)
bench_conf_data.set('GRAVFFT', enable_gravfft)
configure_file(
	input: config_template,
	output: 'Config.h',
	configuration: bench_conf_data
)
bench_inc = include_directories('.')
