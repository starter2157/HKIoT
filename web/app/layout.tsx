import type { Metadata } from 'next';

import './globals.css';

export const metadata: Metadata = {
  title: 'Equipment Monitor',
  description:
    'Live temperature, humidity and motion from an STM32 sensor node, with remote relay control.',
};

export default function RootLayout({ children }: { children: React.ReactNode }) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
